#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include "hsv.h"
 

bool storage_init(void);

bool storage_load(hsv_color_t * p_color);

bool storage_save(const hsv_color_t * p_color);
 
#endif
