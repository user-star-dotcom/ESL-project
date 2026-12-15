#ifndef HSV_H
#define HSV_H
 
#include <stdbool.h>
#include <stdint.h>
 
typedef enum {
    HSV_HUE = 0,   /* оттенок, 0..360 градусов       */
    HSV_SAT,       /* насыщенность, 0..100 процентов */
    HSV_VAL,       /* яркость, 0..100 процентов      */
    HSV_COMP_COUNT
} hsv_component_t;

//++
typedef struct {
    float h;   /* 0..360 */
    float s;   /* 0..100 */
    float v;   /* 0..100 */
} hsv_color_t;
 
void hsv_get_color(hsv_color_t * p_color);
void hsv_set_color(const hsv_color_t * p_color);
//++

void hsv_init(void);
 
void hsv_ramp(hsv_component_t comp, bool active);
 
void hsv_apply(void);
 
float hsv_get(hsv_component_t comp);

void hsv_log(void);

void hsv_set_rgb(uint8_t r, uint8_t g, uint8_t b);//++ws7

void hsv_from_rgb(uint8_t r, uint8_t g, uint8_t b, hsv_color_t * p_color);//++ws8
 
#endif /* HSV_H */
