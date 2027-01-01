#ifndef BOARD_CONSOLE_H
#define BOARD_CONSOLE_H

// The receiving side of the serial console (the UART the log goes to),
// polled: no driver, no interrupt, no RAM. In C because the register access
// of the ESP-IDF (hal/uart_ll.h) is. Board glue: an application does not
// need to change this file.

#ifdef __cplusplus
extern "C" {
#endif

// Up to `max` characters that have arrived, without waiting; returns how
// many (0 almost always: one read of a register then)
int board_console_read(char *buf, int max);

#ifdef __cplusplus
}
#endif

#endif
