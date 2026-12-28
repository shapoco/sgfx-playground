// The serial console's receiver, polled (see console.h). Board glue: an
// application does not need to change this file.

#include "console.h"

#include <stdint.h>

#include "hal/uart_ll.h"
#include "sdkconfig.h"

#ifdef CONFIG_ESP_CONSOLE_UART_NUM
#define CONSOLE_UART CONFIG_ESP_CONSOLE_UART_NUM
#else
#define CONSOLE_UART 0
#endif

int board_console_read(char *buf, int max) {
#if CONSOLE_UART >= 0
  uart_dev_t *const hw = UART_LL_GET_HW(CONSOLE_UART);
  // Nobody else reads the receiver: the ESP-IDF's console has no driver
  // installed here and stdin is not used
  uint32_t n = uart_ll_get_rxfifo_len(hw);
  if (n == 0) return 0;
  if (n > (uint32_t)max) n = (uint32_t)max;
  uart_ll_read_rxfifo(hw, (uint8_t *)buf, n);
  return (int)n;
#else
  (void)buf;
  (void)max;
  return 0;
#endif
}
