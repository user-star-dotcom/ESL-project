#include <stdbool.h>
#include <stdint.h>
 
#include "app_error.h"
#include "app_timer.h"
#include "nrf_drv_clock.h"
#include "nrf_pwr_mgmt.h"
#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"
#include "nrf_log_backend_usb.h"
 
#include "board_config.h"
#include "button.h"
#include "led.h"
#include "hsv.h"
#include "storage.h"

//++
#ifndef ESTC_USB_CLI_ENABLED
#define ESTC_USB_CLI_ENABLED 1
#endif
 
#if ESTC_USB_CLI_ENABLED
#include "cli.h"   //7
#include "palette.h" //8
#endif
//++

static bool m_save_pending = false;///////

#if ESTC_USB_CLI_ENABLED
static void on_cli_color_changed(void)
{
    m_save_pending=true;
}
#endif

typedef enum {
    MODE_NONE = 0,/* no input: LED1 is off*/
    MODE_HUE,/* hue: LED1 blinking slowly*/
    MODE_SAT,/* sat: LED1 blinking fast*/
    MODE_VAL,/* val: LED1 is on */
    MODE_COUNT
} input_mode_t;

static input_mode_t m_mode = MODE_NONE;

//static bool m_save_pending = false;

APP_TIMER_DEF(m_tick_timer);

static hsv_component_t mode_to_component(input_mode_t mode)
{
    switch (mode) {
    case MODE_HUE: return HSV_HUE;
    case MODE_SAT: return HSV_SAT;
    case MODE_VAL: return HSV_VAL;
    default: return HSV_COMP_COUNT;// MODE_NONE
    }
}

static void mode_led_update(void)
{
    static uint16_t blink_cnt;

    switch (m_mode) {
    case MODE_NONE:
        led_mode_set(false);
        blink_cnt = 0;
        break;

    case MODE_VAL:
        led_mode_set(true);
        blink_cnt = 0;
        break;

    case MODE_HUE:
        led_mode_set(blink_cnt < BLINK_SLOW_HALF_TICKS);
        if (++blink_cnt >= 2 * BLINK_SLOW_HALF_TICKS) {
            blink_cnt = 0;
        }
        break;

    case MODE_SAT:
        led_mode_set(blink_cnt < BLINK_FAST_HALF_TICKS);
        if (++blink_cnt >= 2 * BLINK_FAST_HALF_TICKS) {
            blink_cnt = 0;
        }
        break;

    default:
        break;
    }
}

static void tick_handler(void * p_context)
{
    (void)p_context;

    hsv_component_t comp = mode_to_component(m_mode);
    if (comp != HSV_COMP_COUNT) {
        hsv_ramp(comp, button_is_pressed());
    }
    hsv_apply();

    mode_led_update();
}

static void on_button_double_click(void)
{
    m_mode = (input_mode_t)((m_mode + 1) % MODE_COUNT);

    static char * const mode_names[] = {
        "none", "hue", "saturation", "value",
    };
    NRF_LOG_INFO("Input mode: %s", NRF_LOG_PUSH(mode_names[m_mode]));

    if (m_mode == MODE_NONE) {
        m_save_pending = true;
    }
}

static void on_long_press_start(void)
{
    NRF_LOG_INFO("Long press: start");
}//++
 
static void on_long_press_end(void)
{
    NRF_LOG_INFO("Long press: end");
}//++

static void clocks_start(void)
{
    if (!nrf_drv_clock_init_check()) {
        APP_ERROR_CHECK(nrf_drv_clock_init());
    }

    nrf_drv_clock_lfclk_request(NULL);
    while (!nrf_drv_clock_lfclk_is_running()) {
    }
}

static void logs_init(void)
{
    APP_ERROR_CHECK(NRF_LOG_INIT(NULL));
    NRF_LOG_DEFAULT_BACKENDS_INIT();
}

static void storage_init_and_restore(void)//++ Workshop 6
{
    APP_ERROR_CHECK_BOOL(storage_init());
 
    hsv_color_t saved;
    if (storage_load(&saved)) {
        hsv_set_color(&saved);
        NRF_LOG_INFO("Color restored: h=%u s=%u v=%u",
                     (uint32_t)(saved.h + 0.5f),
                     (uint32_t)(saved.s + 0.5f),
                     (uint32_t)(saved.v + 0.5f));
    } else {
        NRF_LOG_INFO("No saved color, using default");
    }
}
 
static void save_color_if_pending(void)//++ Workshop 6
{
    if (!m_save_pending) {
        return;
    }
    m_save_pending = false;
 
    hsv_color_t current;
    hsv_get_color(&current);
    (void)storage_save(&current);
}

int main(void)
{
    clocks_start();
    logs_init();

    APP_ERROR_CHECK(app_timer_init());
    APP_ERROR_CHECK(app_timer_create(&m_tick_timer,
                                     APP_TIMER_MODE_REPEATED,
                                     tick_handler));
    APP_ERROR_CHECK(app_timer_start(m_tick_timer,
                                    APP_TIMER_TICKS(APP_TICK_MS),
                                    NULL));

    led_init();
    led_mode_init();
    button_init();
    button_set_double_click_handler(on_button_double_click);
    button_set_long_press_handlers(on_long_press_start, on_long_press_end);
    hsv_init();

    storage_init_and_restore();//after hsv_init!
    //Wsp 7
    #if ESTC_USB_CLI_ENABLED
        palette_init();//
        cli_init();
        cli_set_color_changed_handler(on_cli_color_changed);
        NRF_LOG_INFO("USB CLI enabled");
    #else
        NRF_LOG_INFO("USB CLI disabled");
    #endif//

    NRF_LOG_INFO("ESL HSV project started (device ID %s)",
                 NRF_LOG_PUSH(DEVICE_ID_STRING));

    //for (;;) {
        //LOG_BACKEND_USB_PROCESS();
        //NRF_LOG_PROCESS();
    //}

    for (;;) {
        if (NRF_LOG_PROCESS() == false) {
            nrf_pwr_mgmt_run();
        }
        LOG_BACKEND_USB_PROCESS();
 
        save_color_if_pending();

        #if ESTC_USB_CLI_ENABLED
        palette_flush();
        #endif
    }
}
