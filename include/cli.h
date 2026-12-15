#ifndef CLI_H
#define CLI_H
 
#include <stdbool.h>
#include <stdint.h>

typedef void (* cli_color_changed_handler_t)(void);

void cli_init(void);

void cli_set_color_changed_handler(cli_color_changed_handler_t handler);

#endif
