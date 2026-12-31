// Network services for the CoreP4X weather station.
//
// The ESP32-P4 has no radio. This board has wired Ethernet on board
// (IP101GRI PHY, RMII) and Wi-Fi only through the optional Stamp-AddOn
// C6 module (ESP32-C6, ESP-Hosted over SDIO). Both are brought up here:
//
//   1. Ethernet first (DHCP). If a cable is connected this alone is
//      enough; no configuration is needed at all.
//   2. Wi-Fi: credentials saved in NVS are used to join as a station.
//      With no credentials (or no IP from either interface), a setup
//      access point "FukuokaWeather-Setup" with a captive portal lets
//      the user enter SSID/password from a phone; they are saved to
//      NVS. The same portal page is served on the LAN address when
//      Ethernet/Wi-Fi is up, so credentials can be changed later.
//      If the C6 module is absent, ESP-Hosted init fails and Wi-Fi is
//      simply unavailable (Ethernet still works).
//
// Weather comes from Open-Meteo (no API key), Fukuoka City, JST.
// Time comes from SNTP. Everything runs in tasks; the frame loop only
// receives copies through app::setWeather()/setNetStatus().

#include "network.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "app.hpp"
#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_crt_bundle.h"
#include "esp_eth.h"
#include "esp_eth_phy_ip101.h"
#include "esp_event.h"
#include "esp_hosted.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace network {
namespace {

const char *TAG = "weather-net";
constexpr const char *SETUP_AP_SSID = "FukuokaWeather-Setup";
// Fukuoka City (near City Hall), Open-Meteo forecast, JST.
constexpr const char *WEATHER_URL =
    "https://api.open-meteo.com/v1/forecast?latitude=33.5904&longitude=130.4017"
    "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
    "precipitation,weather_code,cloud_cover,wind_speed_10m,wind_direction_10m,is_day"
    "&hourly=temperature_2m,weather_code,precipitation_probability"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
    "precipitation_probability_max,sunrise,sunset"
    "&timezone=Asia%2FTokyo&forecast_days=6&wind_speed_unit=ms";

EventGroupHandle_t netEvents = nullptr;
constexpr EventBits_t BIT_ETH_IP = 1 << 0;
constexpr EventBits_t BIT_WIFI_IP = 1 << 1;
constexpr EventBits_t BIT_ANY_IP = BIT_ETH_IP | BIT_WIFI_IP;

bool ethUp = false;
bool wifiAvailable = false;   // C6 module answered ESP-Hosted init
bool wifiUp = false;
bool apMode = false;
bool sntpStarted = false;
char ethIp[24] = "";
char wifiIp[24] = "";
char savedSsid[33] = "";
char savedPass[65] = "";
httpd_handle_t httpServer = nullptr;
volatile bool portalRestartSta = false;

void publishStatus() {
  app::NetStatus n;
  if (ethUp) {
    n.state = 1;
    std::snprintf(n.detail, sizeof(n.detail), "%s", ethIp);
  } else if (wifiUp) {
    n.state = 2;
    std::snprintf(n.detail, sizeof(n.detail), "%s", wifiIp);
  } else if (apMode) {
    n.state = 3;
    std::snprintf(n.detail, sizeof(n.detail), "%s", SETUP_AP_SSID);
  } else if (wifiAvailable || ethIp[0]) {
    n.state = 4;
    std::snprintf(n.detail, sizeof(n.detail), "%s", savedSsid);
  } else {
    n.state = 0;
    n.detail[0] = '\0';
  }
  app::setNetStatus(n);
}

void startSntpOnce() {
  if (sntpStarted) return;
  sntpStarted = true;
  esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
      2, ESP_SNTP_SERVER_LIST("ntp.nict.jp", "pool.ntp.org"));
  esp_netif_sntp_init(&cfg);
  ESP_LOGI(TAG, "SNTP started (JST)");
}

// ------------------------------------------------------------- NVS creds
void loadCredentials() {
  nvs_handle_t h;
  if (nvs_open("weather", NVS_READONLY, &h) != ESP_OK) return;
  size_t len = sizeof(savedSsid);
  nvs_get_str(h, "ssid", savedSsid, &len);
  len = sizeof(savedPass);
  nvs_get_str(h, "pass", savedPass, &len);
  nvs_close(h);
}
void saveCredentials(const char *ssid, const char *pass) {
  std::snprintf(savedSsid, sizeof(savedSsid), "%s", ssid);
  std::snprintf(savedPass, sizeof(savedPass), "%s", pass);
  nvs_handle_t h;
  if (nvs_open("weather", NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_str(h, "ssid", savedSsid);
    nvs_set_str(h, "pass", savedPass);
    nvs_commit(h);
    nvs_close(h);
  }
  ESP_LOGI(TAG, "Wi-Fi credentials saved for SSID \"%s\"", savedSsid);
}
void clearCredentials() {
  savedSsid[0] = savedPass[0] = '\0';
  nvs_handle_t h;
  if (nvs_open("weather", NVS_READWRITE, &h) == ESP_OK) {
    nvs_erase_key(h, "ssid");
    nvs_erase_key(h, "pass");
    nvs_commit(h);
    nvs_close(h);
  }
}

// ---------------------------------------------------------------- Ethernet
// CoreP4X onboard IP101GRI: RMII CLK=32 (50 MHz from PHY), TXEN=33,
// TXD0=41, TXD1=35, CRS_DV=28, RXD0=29, RXD1=30, MDC=31, MDIO=36,
// RESET_N=52, PHY address 1. (M5Stack docs + factory demo pin map.)
esp_eth_handle_t ethHandle = nullptr;

void ethEvent(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == ETH_EVENT) {
    if (id == ETHERNET_EVENT_CONNECTED) ESP_LOGI(TAG, "Ethernet link up");
    if (id == ETHERNET_EVENT_DISCONNECTED) {
      ESP_LOGW(TAG, "Ethernet link down");
      ethUp = false;
      xEventGroupClearBits(netEvents, BIT_ETH_IP);
      publishStatus();
    }
  } else if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP) {
    auto *ev = (ip_event_got_ip_t *)data;
    std::snprintf(ethIp, sizeof(ethIp), IPSTR, IP2STR(&ev->ip_info.ip));
    ESP_LOGI(TAG, "Ethernet IP %s", ethIp);
    ethUp = true;
    xEventGroupSetBits(netEvents, BIT_ETH_IP);
    startSntpOnce();
    publishStatus();
  }
}

bool startEthernet() {
  esp_netif_config_t netifCfg = ESP_NETIF_DEFAULT_ETH();
  esp_netif_t *netif = esp_netif_new(&netifCfg);
  if (!netif) return false;

  eth_mac_config_t macCfg = ETH_MAC_DEFAULT_CONFIG();
  eth_phy_config_t phyCfg = ETH_PHY_DEFAULT_CONFIG();
  phyCfg.phy_addr = 1;
  phyCfg.reset_gpio_num = 52;
  // Not ETH_ESP32_EMAC_DEFAULT_CONFIG(): for the ESP32-P4, ESP-IDF 5.5.4 listed
  // its members out of declaration order, which C++ rejects. The same values:
  eth_esp32_emac_config_t emacCfg = {};
  emacCfg.interface = EMAC_DATA_INTERFACE_RMII;
  emacCfg.dma_burst_len = ETH_DMA_BURST_LEN_32;
  emacCfg.clock_config_out_in.rmii.clock_mode = EMAC_CLK_EXT_IN;
  emacCfg.clock_config_out_in.rmii.clock_gpio = -1;
  emacCfg.smi_gpio.mdc_num = 31;
  emacCfg.smi_gpio.mdio_num = 36;
  emacCfg.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
  emacCfg.clock_config.rmii.clock_gpio = 32;
  emacCfg.emac_dataif_gpio.rmii.tx_en_num = 33;
  emacCfg.emac_dataif_gpio.rmii.txd0_num = 41;
  emacCfg.emac_dataif_gpio.rmii.txd1_num = 35;
  emacCfg.emac_dataif_gpio.rmii.crs_dv_num = 28;
  emacCfg.emac_dataif_gpio.rmii.rxd0_num = 29;
  emacCfg.emac_dataif_gpio.rmii.rxd1_num = 30;

  esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emacCfg, &macCfg);
  esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phyCfg);
  if (!mac || !phy) return false;
  esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
  if (esp_eth_driver_install(&cfg, &ethHandle) != ESP_OK) return false;
  esp_netif_attach(netif, esp_eth_new_netif_glue(ethHandle));
  esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, ethEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, ethEvent, nullptr);
  esp_eth_start(ethHandle);
  ESP_LOGI(TAG, "Ethernet started (DHCP)");
  return true;
}

// -------------------------------------------------------------------- Wi-Fi
// Stamp-AddOn C6 on SDIO (pins in sdkconfig.defaults: CLK=43 CMD=44
// D0..D3=45..48, reset=42), ESP-Hosted + esp_wifi_remote give the
// standard esp_wifi API.
void wifiEvent(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT) {
    if (id == WIFI_EVENT_STA_DISCONNECTED) {
      wifiUp = false;
      xEventGroupClearBits(netEvents, BIT_WIFI_IP);
      publishStatus();
      if (savedSsid[0]) portalRestartSta = true;  // supervisor reconnects
    }
    if (id == WIFI_EVENT_AP_STACONNECTED)
      ESP_LOGI(TAG, "Setup portal: a phone connected to the AP");
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto *ev = (ip_event_got_ip_t *)data;
    std::snprintf(wifiIp, sizeof(wifiIp), IPSTR, IP2STR(&ev->ip_info.ip));
    ESP_LOGI(TAG, "Wi-Fi IP %s", wifiIp);
    wifiUp = true;
    xEventGroupSetBits(netEvents, BIT_WIFI_IP);
    startSntpOnce();
    if (apMode) {
      // Provisioned: drop the setup AP, keep the station.
      apMode = false;
      esp_wifi_set_mode(WIFI_MODE_STA);
    }
    publishStatus();
  }
}

void connectSta() {
  if (!savedSsid[0]) return;
  wifi_config_t cfg = {};
  // SSID/password fields are not NUL-terminated in wifi_config_t; copy the
  // bounded strings (savedSsid[33] / savedPass[65]) without the terminator.
  std::memcpy(cfg.sta.ssid, savedSsid,
              std::min(sizeof(cfg.sta.ssid), std::strlen(savedSsid)));
  std::memcpy(cfg.sta.password, savedPass,
              std::min(sizeof(cfg.sta.password), std::strlen(savedPass)));
  cfg.sta.threshold.authmode = savedPass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
  esp_wifi_set_config(WIFI_IF_STA, &cfg);
  esp_wifi_connect();
  ESP_LOGI(TAG, "Wi-Fi connecting to \"%s\"", savedSsid);
  publishStatus();
}

void startSetupAp() {
  if (apMode || !wifiAvailable) return;
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  wifi_config_t cfg = {};
  std::snprintf((char *)cfg.ap.ssid, sizeof(cfg.ap.ssid), "%s", SETUP_AP_SSID);
  cfg.ap.ssid_len = std::strlen(SETUP_AP_SSID);
  cfg.ap.channel = 1;
  cfg.ap.max_connection = 4;
  cfg.ap.authmode = WIFI_AUTH_OPEN;
  esp_wifi_set_config(WIFI_IF_AP, &cfg);
  apMode = true;
  ESP_LOGI(TAG, "Setup AP \"%s\" up (open, captive portal at 192.168.4.1)",
           SETUP_AP_SSID);
  publishStatus();
}

bool startWifi() {
  ESP_LOGI(TAG, "[boot] Wi-Fi init start (C6 via ESP-Hosted; absent module "
                "must fail soft)");
  esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();
  esp_err_t err = esp_hosted_init();
  ESP_LOGI(TAG, "[boot] esp_hosted_init -> %s", esp_err_to_name(err));
  if (err != ESP_OK) {
    ESP_LOGW(TAG,
             "ESP-Hosted init failed (%s): no C6 Wi-Fi module? "
             "Ethernet only.",
             esp_err_to_name(err));
    return false;
  }
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  err = esp_wifi_init(&cfg);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "esp_wifi_init failed: %s", esp_err_to_name(err));
    return false;
  }
  esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifiEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifiEvent, nullptr);
  err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "esp_wifi_set_mode failed: %s (Ethernet only)",
             esp_err_to_name(err));
    return false;
  }
  err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "esp_wifi_start failed: %s (Ethernet only)",
             esp_err_to_name(err));
    return false;
  }
  wifiAvailable = true;
  ESP_LOGI(TAG, "[boot] Wi-Fi (C6 via ESP-Hosted) initialized");
  if (savedSsid[0]) {
    connectSta();
  } else {
    startSetupAp();
  }
  return true;
}

// ---------------------------------------------------------- setup portal
const char *PORTAL_HTML =
    "<!DOCTYPE html><html lang=\"ja\"><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>福岡市ウェザーステーション Wi-Fi設定</title>"
    "<style>body{font-family:sans-serif;margin:2em auto;max-width:22em;"
    "padding:0 1em;color:#123}label{display:block;margin:1em 0 .3em}"
    "input{width:100%;padding:.6em;font-size:1em;box-sizing:border-box}"
    "button{margin-top:1.4em;width:100%;padding:.8em;font-size:1em;"
    "background:#1a7f37;color:#fff;border:0;border-radius:.4em}</style>"
    "</head><body><h2>Wi-Fi設定</h2>"
    "<p>福岡市ウェザーステーションが接続する2.4GHz Wi-Fiを入力してください。"
    "設定は本体に保存されます。</p>"
    "<form method=\"POST\" action=\"/save\">"
    "<label>SSID</label><input name=\"ssid\" required maxlength=\"32\">"
    "<label>パスワード</label><input name=\"pass\" type=\"password\" maxlength=\"64\">"
    "<button type=\"submit\">保存して接続</button></form>"
    "<p style=\"color:#567;font-size:.85em\">有線LAN接続時は設定不要です。"
    "Wi-Fiには別売りのStamp-AddOn C6モジュールが必要です。</p>"
    "</body></html>";

esp_err_t portalGet(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_send(req, PORTAL_HTML, HTTPD_RESP_USE_STRLEN);
}

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
void urlDecode(char *dst, size_t dstSize, const char *src, size_t len) {
  size_t o = 0;
  for (size_t i = 0; i < len && o + 1 < dstSize; i++) {
    if (src[i] == '%' && i + 2 < len && hexVal(src[i + 1]) >= 0 &&
        hexVal(src[i + 2]) >= 0) {
      dst[o++] = (char)(hexVal(src[i + 1]) * 16 + hexVal(src[i + 2]));
      i += 2;
    } else if (src[i] == '+') {
      dst[o++] = ' ';
    } else {
      dst[o++] = src[i];
    }
  }
  dst[o] = '\0';
}
bool formField(const char *body, const char *name, char *dst, size_t dstSize) {
  const size_t nameLen = std::strlen(name);
  for (const char *p = body; *p; p++) {
    if ((p == body || p[-1] == '&') && std::strncmp(p, name, nameLen) == 0 &&
        p[nameLen] == '=') {
      const char *v = p + nameLen + 1;
      const char *end = std::strchr(v, '&');
      urlDecode(dst, dstSize, v, end ? (size_t)(end - v) : std::strlen(v));
      return true;
    }
  }
  return false;
}

esp_err_t portalSave(httpd_req_t *req) {
  char body[512] = "";
  int received = httpd_req_recv(req, body, sizeof(body) - 1);
  if (received < 0) return ESP_FAIL;
  body[received] = '\0';
  char ssid[33] = "", pass[65] = "";
  formField(body, "ssid", ssid, sizeof(ssid));
  formField(body, "pass", pass, sizeof(pass));
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  if (!ssid[0]) {
    httpd_resp_send(req, "<p>SSIDが空です。<a href=\"/\">戻る</a></p>",
                    HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
  }
  saveCredentials(ssid, pass);
  char msg[256];
  std::snprintf(msg, sizeof(msg),
                "<!DOCTYPE html><meta charset=\"utf-8\">"
                "<p>「%s」に接続しています。本体の画面で状態を確認してください。</p>",
                ssid);
  httpd_resp_send(req, msg, HTTPD_RESP_USE_STRLEN);
  portalRestartSta = true;  // network task reconnects the station
  return ESP_OK;
}

esp_err_t portalRedirect(httpd_req_t *req, httpd_err_code_t) {
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
  return httpd_resp_send(req, nullptr, 0);
}

void startHttpServer() {
  if (httpServer) return;
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 8192;
  if (httpd_start(&httpServer, &cfg) != ESP_OK) return;
  httpd_uri_t get = {"/", HTTP_GET, portalGet, nullptr};
  httpd_uri_t save = {"/save", HTTP_POST, portalSave, nullptr};
  httpd_register_uri_handler(httpServer, &get);
  httpd_register_uri_handler(httpServer, &save);
  httpd_register_err_handler(httpServer, HTTPD_404_NOT_FOUND, portalRedirect);
  ESP_LOGI(TAG, "Setup portal HTTP server up");
}

// Captive-portal DNS: answer every A query with 192.168.4.1 while the
// setup AP is on, so phones pop the portal open by themselves.
void dnsTask(void *) {
  int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0) vTaskDelete(nullptr);
  sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(53);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(sock, (sockaddr *)&addr, sizeof(addr)) < 0) vTaskDelete(nullptr);
  uint8_t buf[512];
  while (true) {
    sockaddr_in from;
    socklen_t fromLen = sizeof(from);
    int n = recvfrom(sock, buf, sizeof(buf), 0, (sockaddr *)&from, &fromLen);
    if (n < 12 || !apMode) continue;
    // Build a response: copy header+question, append one A answer.
    uint8_t resp[512];
    std::memcpy(resp, buf, n);
    resp[2] = 0x81; resp[3] = 0x80;          // response, no error
    resp[6] = 0; resp[7] = 1;                // one answer
    resp[8] = resp[9] = resp[10] = resp[11] = 0;
    int o = n;
    const uint8_t answer[] = {0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01,
                              0x00, 0x00, 0x00, 0x3C, 0x00, 0x04,
                              192, 168, 4, 1};
    if (o + (int)sizeof(answer) > (int)sizeof(resp)) continue;
    std::memcpy(resp + o, answer, sizeof(answer));
    o += sizeof(answer);
    sendto(sock, resp, o, 0, (sockaddr *)&from, fromLen);
  }
}

// ------------------------------------------------------------- weather fetch
double jsonNum(const cJSON *obj, const char *key, double fallback = 0.0) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
  return cJSON_IsNumber(v) ? v->valuedouble : fallback;
}
double jsonArrNum(const cJSON *arr, int i, double fallback = 0.0) {
  const cJSON *v = cJSON_GetArrayItem(arr, i);
  return cJSON_IsNumber(v) ? v->valuedouble : fallback;
}
// "2026-12-19T07:12" -> 7.2 ; returns -1 on failure.
float parseHour(const char *s) {
  int hh = 0, mm = 0;
  const char *t = std::strchr(s, 'T');
  if (!t || std::sscanf(t + 1, "%d:%d", &hh, &mm) < 1) return -1.0f;
  return hh + mm / 60.0f;
}

bool fetchWeather() {
  esp_http_client_config_t cfg = {};
  cfg.url = WEATHER_URL;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.timeout_ms = 15000;
  cfg.buffer_size = 4096;
  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (!client) return false;
  bool ok = false;
  char *body = nullptr;
  if (esp_http_client_open(client, 0) == ESP_OK) {
    int contentLen = esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status == 200) {
      const int cap = 64 * 1024;
      body = (char *)std::malloc(cap);
      int total = 0;
      if (body) {
        while (total < cap - 1) {
          int r = esp_http_client_read(client, body + total, cap - 1 - total);
          if (r < 0) { total = -1; break; }
          if (r == 0) break;
          total += r;
        }
        if (total > 0) body[total] = '\0';
        else { std::free(body); body = nullptr; }
      }
      (void)contentLen;
    } else {
      ESP_LOGW(TAG, "Open-Meteo HTTP %d", status);
    }
  }
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  if (!body) return false;

  cJSON *root = cJSON_Parse(body);
  std::free(body);
  if (!root) {
    ESP_LOGW(TAG, "Open-Meteo JSON parse failed");
    return false;
  }
  const cJSON *cur = cJSON_GetObjectItemCaseSensitive(root, "current");
  const cJSON *hourly = cJSON_GetObjectItemCaseSensitive(root, "hourly");
  const cJSON *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
  if (cur && hourly && daily) {
    app::Weather w;
    w.valid = true;
    w.temp = (float)jsonNum(cur, "temperature_2m");
    w.feels = (float)jsonNum(cur, "apparent_temperature", w.temp);
    w.humidity = (float)jsonNum(cur, "relative_humidity_2m");
    w.precipMm = (float)jsonNum(cur, "precipitation");
    w.code = (int)jsonNum(cur, "weather_code");
    w.cloudCover = (int)jsonNum(cur, "cloud_cover", -1);
    w.windMs = (float)jsonNum(cur, "wind_speed_10m");
    w.windDir = (float)jsonNum(cur, "wind_direction_10m");
    w.isDay = jsonNum(cur, "is_day", 1) > 0.5;
    const cJSON *curTime = cJSON_GetObjectItemCaseSensitive(cur, "time");
    int curHour = 0;
    if (cJSON_IsString(curTime)) {
      int y, mo, d, hh, mm;
      if (std::sscanf(curTime->valuestring, "%d-%d-%dT%d:%d", &y, &mo, &d,
                      &hh, &mm) == 5) {
        curHour = hh;
        std::snprintf(w.updated, sizeof(w.updated), "%d/%d %d:%02d", mo, d,
                      hh, mm);
      }
    }
    // Hourly: from the current hour, every 2 hours, 6 entries. The
    // hourly arrays start at 00:00 today (JST) and run for days.
    const cJSON *hTemp = cJSON_GetObjectItemCaseSensitive(hourly, "temperature_2m");
    const cJSON *hCode = cJSON_GetObjectItemCaseSensitive(hourly, "weather_code");
    const cJSON *hProb = cJSON_GetObjectItemCaseSensitive(hourly, "precipitation_probability");
    const int hCount = cJSON_GetArraySize(hTemp);
    w.hourlyCount = 0;
    for (int i = 0; i < 6; i++) {
      const int idx = curHour + i * 2;
      if (idx >= hCount) break;
      app::HourlyForecast &h = w.hourly[w.hourlyCount++];
      h.hour = idx % 24;
      h.temp = (float)jsonArrNum(hTemp, idx);
      h.code = (int)jsonArrNum(hCode, idx);
      const cJSON *p = cJSON_GetArrayItem(hProb, idx);
      h.precipProb = cJSON_IsNumber(p) ? (int)p->valuedouble : -1;
    }
    // Daily: today + 4.
    const cJSON *dTime = cJSON_GetObjectItemCaseSensitive(daily, "time");
    const cJSON *dCode = cJSON_GetObjectItemCaseSensitive(daily, "weather_code");
    const cJSON *dHi = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_max");
    const cJSON *dLo = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_min");
    const cJSON *dProb = cJSON_GetObjectItemCaseSensitive(daily, "precipitation_probability_max");
    const cJSON *dSunrise = cJSON_GetObjectItemCaseSensitive(daily, "sunrise");
    const cJSON *dSunset = cJSON_GetObjectItemCaseSensitive(daily, "sunset");
    const int dCount = cJSON_GetArraySize(dTime);
    w.dailyCount = 0;
    for (int i = 0; i < 5 && i < dCount; i++) {
      app::DailyForecast &df = w.daily[w.dailyCount++];
      const cJSON *t = cJSON_GetArrayItem(dTime, i);
      int y = 2026, mo = 1, d = 1;
      if (cJSON_IsString(t))
        std::sscanf(t->valuestring, "%d-%d-%d", &y, &mo, &d);
      df.month = mo;
      df.day = d;
      std::tm tm = {};
      tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
      tm.tm_hour = 12;
      std::mktime(&tm);
      df.weekday = tm.tm_wday;
      df.code = (int)jsonArrNum(dCode, i);
      df.hi = (float)jsonArrNum(dHi, i);
      df.lo = (float)jsonArrNum(dLo, i);
      const cJSON *p = cJSON_GetArrayItem(dProb, i);
      df.precipProb = cJSON_IsNumber(p) ? (int)p->valuedouble : -1;
    }
    const cJSON *sr = cJSON_GetArrayItem(dSunrise, 0);
    const cJSON *ss = cJSON_GetArrayItem(dSunset, 0);
    if (cJSON_IsString(sr)) {
      float h = parseHour(sr->valuestring);
      if (h >= 0) w.sunriseHour = h;
    }
    if (cJSON_IsString(ss)) {
      float h = parseHour(ss->valuestring);
      if (h >= 0) w.sunsetHour = h;
    }
    app::setWeather(w);
    ESP_LOGI(TAG, "Weather updated: %.1fC code %d (Fukuoka)", (double)w.temp,
             w.code);
    ok = true;
  }
  cJSON_Delete(root);
  return ok;
}

void weatherTask(void *) {
  while (true) {
    xEventGroupWaitBits(netEvents, BIT_ANY_IP, pdFALSE, pdFALSE,
                        portMAX_DELAY);
    const bool ok = fetchWeather();
    // Refresh every 15 minutes; retry sooner after a failure.
    vTaskDelay(pdMS_TO_TICKS(ok ? 15 * 60 * 1000 : 60 * 1000));
  }
}

// Watchdog-ish supervisor: if nothing has an IP after a while and Wi-Fi
// hardware exists, make sure the setup AP is available; handle portal
// reconnect requests.
void supervisorTask(void *) {
  int noIpSeconds = 0;
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (portalRestartSta) {
      portalRestartSta = false;
      if (wifiAvailable) {
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(300));
        connectSta();
      }
    }
    const EventBits_t bits = xEventGroupGetBits(netEvents);
    if (bits & BIT_ANY_IP) {
      noIpSeconds = 0;
    } else {
      noIpSeconds++;
      if (noIpSeconds == 45 && wifiAvailable && !apMode) {
        ESP_LOGW(TAG, "No IP after 45s: starting setup AP");
        startSetupAp();
      }
    }
  }
}

// Wi-Fi comes up last and late, in its own task: ESP-Hosted probing for
// an absent C6 module can take seconds (RPC timeouts) and must never
// delay or endanger the display, Ethernet, or the serial console.
void wifiInitTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(8000));
  startWifi();
  publishStatus();
  ESP_LOGI(TAG, "[boot] Wi-Fi init done (module %s)",
           wifiAvailable ? "present" : "absent/unavailable");
  vTaskDelete(nullptr);
}

// A task that does not start (no internal RAM left for its stack) would
// otherwise only show as a screen without data
void startTask(TaskFunction_t fn, const char *name, uint32_t stackBytes) {
  if (xTaskCreate(fn, name, stackBytes, nullptr, 3, nullptr) != pdPASS)
    ESP_LOGE(TAG, "Task %s not created: no room for its stack (%u bytes)", name,
             (unsigned)stackBytes);
}

void networkTask(void *) {
  ESP_LOGI(TAG, "[boot] network task start");
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs_flash_init();
  }
  setenv("TZ", "JST-9", 1);
  tzset();
  esp_netif_init();
  esp_event_loop_create_default();
  netEvents = xEventGroupCreate();
  loadCredentials();
  publishStatus();

  ESP_LOGI(TAG, "[boot] starting Ethernet");
  if (!startEthernet())
    ESP_LOGW(TAG, "[boot] Ethernet init failed (continuing offline)");
  startHttpServer();
  startTask(dnsTask, "dns", 4096);
  startTask(weatherTask, "weather", 12288);
  startTask(supervisorTask, "netsup", 4096);
  // Wi-Fi last and delayed (see wifiInitTask): the display and the
  // serial console are already running by then, whatever the C6 does.
  startTask(wifiInitTask, "wifi-init", 8192);
  ESP_LOGI(TAG, "[boot] network services started (Wi-Fi probe in 8s)");
  publishStatus();
  vTaskDelete(nullptr);
}

}  // namespace

void start() {
  xTaskCreate(networkTask, "network", 8192, nullptr, 4, nullptr);
}

bool handleCommand(const char *line) {
  char cmd[32] = "";
  std::sscanf(line, "%31s", cmd);
  if (!std::strcmp(cmd, "wifi")) {
    // wifi <ssid> <password>  (password may be omitted for open APs;
    // SSIDs with spaces need the portal instead)
    char ssid[33] = "", pass[65] = "";
    if (std::sscanf(line, "%*s %32s %64s", ssid, pass) >= 1) {
      saveCredentials(ssid, pass);
      portalRestartSta = true;
      std::printf("Wi-Fi credentials saved; connecting to %s\n", ssid);
    } else {
      std::printf("usage: wifi <ssid> <password>\n");
    }
    return true;
  }
  if (!std::strcmp(cmd, "wifi-clear")) {
    clearCredentials();
    std::printf("Wi-Fi credentials cleared\n");
    return true;
  }
  if (!std::strcmp(cmd, "net")) {
    std::printf("eth %s %s, wifi %s %s (module %s, AP %s), ssid \"%s\"\n",
                ethUp ? "up" : "down", ethIp, wifiUp ? "up" : "down", wifiIp,
                wifiAvailable ? "present" : "absent", apMode ? "on" : "off",
                savedSsid);
    return true;
  }
  return false;
}

}  // namespace network
