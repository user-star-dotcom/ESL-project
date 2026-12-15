#ifndef PALETTE_H
#define PALETTE_H
 
#include <stdbool.h>
#include <stdint.h>
 
#include "hsv.h"
#include "storage.h"
 
#define PALETTE_MAX_COLORS 10
 
bool palette_init(void);
bool palette_add(const char * p_name, const hsv_color_t * p_color);
bool palette_del(const char * p_name);
bool palette_find(const char * p_name, hsv_color_t * p_color);
uint8_t palette_count(void);
bool palette_get(uint8_t index, const char ** p_name, hsv_color_t * p_color);
void palette_flush(void);

#endif
