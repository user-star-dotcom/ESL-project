#include "hsv.h"
 
#include <math.h>
#include <stdint.h>
 
#include "board_config.h"
#include "led.h"

#include "nrf_log.h"//++
 
static float   m_hsv[HSV_COMP_COUNT];//H, S, V
static int8_t  m_dir[HSV_COMP_COUNT];//dir
static uint8_t m_ramp_cnt;//ticks count
 
static const float m_step[HSV_COMP_COUNT] = {
    HSV_HUE_STEP,
    HSV_SV_STEP,
    HSV_SV_STEP,
};
 
static float comp_max(hsv_component_t comp)
{
    return (comp == HSV_HUE) ? 360.0f : 100.0f;
}
 
void hsv_init(void)
{
    /*i`ve taken first two numbers as initial color*/
    m_hsv[HSV_HUE] = 360.0f * (float)DEVICE_ID_HUE_PCT / 100.0f;
    m_hsv[HSV_SAT] = 100.0f;
    m_hsv[HSV_VAL] = 100.0f;
 
    //direction
    m_dir[HSV_HUE] = 1;
    m_dir[HSV_SAT] = -1;
    m_dir[HSV_VAL] = -1;
 
    m_ramp_cnt = 0;
}

void hsv_ramp(hsv_component_t comp, bool active)
{
    if (!active || comp >= HSV_COMP_COUNT) {
        return;
    }
 
    if (++m_ramp_cnt < HSV_RAMP_TICKS) {
        return;
    }
    m_ramp_cnt = 0;
 
    float v = m_hsv[comp] + (float)m_dir[comp] * m_step[comp];
    float max = comp_max(comp);
 
    if (v >= max) {
        v = max;
        m_dir[comp] = -1;
    } else if (v <= 0.0f) {
        v = 0.0f;
        m_dir[comp] = 1;
    }
 
    m_hsv[comp] = v;
    
    hsv_log();//++
}
/*HSV -> RGB*/
static void hsv_to_rgb(float h, float s_pct, float v_pct,
                       uint8_t * p_r, uint8_t * p_g, uint8_t * p_b)
{
    float s  = s_pct / 100.0f;
    float v  = v_pct / 100.0f;
    float c  = v * s;
    float hp = h / 60.0f;
    float x  = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
    float m  = v - c;
 
    float r = 0.0f, g = 0.0f, b = 0.0f;
 
    if (hp < 1.0f) { r = c; g = x; }
    else if (hp < 2.0f) { r = x; g = c; }
    else if (hp < 3.0f) { g = c; b = x; }
    else if (hp < 4.0f) { g = x; b = c; }
    else if (hp < 5.0f) { r = x; b = c; }
    else { r = c; b = x; }
 
    *p_r = (uint8_t)((r + m) * 255.0f + 0.5f);
    *p_g = (uint8_t)((g + m) * 255.0f + 0.5f);
    *p_b = (uint8_t)((b + m) * 255.0f + 0.5f);
}
 
void hsv_apply(void)
{
    uint8_t r, g, b;
 
    hsv_to_rgb(m_hsv[HSV_HUE], m_hsv[HSV_SAT], m_hsv[HSV_VAL],
               &r, &g, &b);
    led_set_rgb(r, g, b);
}
 
float hsv_get(hsv_component_t comp)
{
    return (comp < HSV_COMP_COUNT) ? m_hsv[comp] : 0.0f;
}

void hsv_log(void)//++
{
    NRF_LOG_INFO("h=%u s=%u v=%u",
                 (uint32_t)(m_hsv[HSV_HUE] + 0.5f),
                 (uint32_t)(m_hsv[HSV_SAT] + 0.5f),
                 (uint32_t)(m_hsv[HSV_VAL] + 0.5f));
}

//++
void hsv_get_color(hsv_color_t * p_color)//++ Workshop 6
{
    if (p_color == NULL) {
        return;
    }
    p_color->h = m_hsv[HSV_HUE];
    p_color->s = m_hsv[HSV_SAT];
    p_color->v = m_hsv[HSV_VAL];
}
 
void hsv_set_color(const hsv_color_t * p_color)//++ Workshop 6
{
    if (p_color == NULL) {
        return;
    }
    m_hsv[HSV_HUE] = p_color->h;
    m_hsv[HSV_SAT] = p_color->s;
    m_hsv[HSV_VAL] = p_color->v;
 
    //сброс
    m_dir[HSV_HUE] = 1;
    m_dir[HSV_SAT] = -1;
    m_dir[HSV_VAL] = -1;
    m_ramp_cnt = 0;
 
    hsv_apply();
}


//* RGB -> HSV без изменения текущего цвета Ws8 */
void hsv_from_rgb(uint8_t r, uint8_t g, uint8_t b, hsv_color_t * p_color)
{
    if (p_color == NULL) {
        return;
    }
 
    float rf = r / 255.0f;
    float gf = g / 255.0f;
    float bf = b / 255.0f;
 
    float max = rf;
    if (gf > max) { max = gf; }
    if (bf > max) { max = bf; }
 
    float min = rf;
    if (gf < min) { min = gf; }
    if (bf < min) { min = bf; }
 
    float delta = max - min;
 
    float h = 0.0f;
    float s = (max > 0.0f) ? (delta / max) * 100.0f : 0.0f;
    float v = max * 100.0f;
 
    if (delta > 0.0f) {
        if (max == rf) {
            h = 60.0f * fmodf((gf - bf) / delta, 6.0f);
        } else if (max == gf) {
            h = ((bf - rf) / delta + 2.0f) * 60.0f;
        } else {
            h = ((rf - gf) / delta + 4.0f) * 60.0f;
        }
        if (h < 0.0f) {
            h += 360.0f;
        }
    }
 
    p_color->h = h;
    p_color->s = s;
    p_color->v = v;
}
 
void hsv_set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    hsv_color_t color;
    hsv_from_rgb(r, g, b, &color);
    hsv_set_color(&color);
}
//
