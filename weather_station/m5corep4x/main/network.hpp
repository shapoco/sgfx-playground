// Board network services: Ethernet (onboard IP101), Wi-Fi through the
// optional Stamp-AddOn C6 module (ESP-Hosted over SDIO), provisioning
// portal, SNTP and the Open-Meteo weather fetch. Started from
// startServices() in main.cpp; results reach the application through
// app::setWeather() / app::setNetStatus().
#ifndef NETWORK_HPP
#define NETWORK_HPP

namespace network {

// Start everything in its own task (never blocks the frame loop).
void start();

// Serial console lines for the network ("wifi <ssid> <password>",
// "wifi-clear", "net"). Returns true when the line was handled here.
bool handleCommand(const char *line);

}  // namespace network

#endif
