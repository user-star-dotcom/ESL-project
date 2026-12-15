#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include <stdint.h>
#include "hsv.h"

#define PALETTE_NAME_MAX_LEN  15
#define STORAGE_PALETTE_MAX   10

typedef struct {
    char name[PALETTE_NAME_MAX_LEN + 1];
    hsv_color_t color;
} palette_entry_t;

bool storage_init(void);

bool storage_load(hsv_color_t * p_color);
bool storage_save(const hsv_color_t * p_color);

bool storage_palette_load(palette_entry_t * p_entries, uint8_t * p_count);
bool storage_palette_save(const palette_entry_t * p_entries, uint8_t count);
 
#endif
