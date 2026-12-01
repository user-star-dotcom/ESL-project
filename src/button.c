#include "button.h"
 
#include "board_config.h"
#include "app_error.h"
#include "app_timer.h"
#include "nrf_gpio.h"
#include "nrfx_gpiote.h"
 
/*
 * Конечный автомат кнопки (Workshop 6):
 *
 *  IDLE --press--> PRESSED --(удержание >= LONG_PRESS_MS)--> LONG
 *  PRESSED --release--> WAIT_SECOND --(press в окне)--> PRESSED (double click)
 *  WAIT_SECOND --(окно истекло)--> IDLE (single click)
 *  LONG --release--> IDLE (никаких кликов после длинного нажатия)
 *
 * Любой фронт (нажатие И отпускание, первый И второй клик) проходит
 * через таймер дребезга: решение принимается только по устоявшемуся уровню.
 */
 
typedef enum {
    BTN_STATE_IDLE,         /* ждём нажатия                            */
    BTN_STATE_PRESSED,      /* нажатие подтверждено, ждём отпускания   */
    BTN_STATE_LONG,         /* длинное нажатие активно                 */
    BTN_STATE_WAIT_SECOND   /* был клик, ждём второй в окне            */
} button_state_t;
 
static button_state_t m_state = BTN_STATE_IDLE;
 
static button_double_click_handler_t m_double_click_handler;
static button_single_click_handler_t m_single_click_handler;
static button_long_press_handler_t   m_long_press_start_handler;
static button_long_press_handler_t   m_long_press_end_handler;
 
APP_TIMER_DEF(m_debounce_timer); /* 30 мс на каждый фронт                */
APP_TIMER_DEF(m_hold_timer);     /* LONG_PRESS_MS                        */
APP_TIMER_DEF(m_click_timer);    /* окно DOUBLE_CLICK_WINDOW_MS          */
 
static bool m_pressed;
static bool m_second_click;        /* это отпускание второго клика пары */
static bool m_long_press_reported; /* long_press_start уже отправлен    */
 
static bool pin_is_pressed_raw(void)
{
    return nrf_gpio_pin_read(BUTTON_PIN) == BUTTON_PRESSED_LEVEL;
}
 
static void press_confirmed(void)
{
    switch (m_state) {
    case BTN_STATE_IDLE:
        m_state = BTN_STATE_PRESSED;
        m_long_press_reported = false;
        (void)app_timer_start(m_hold_timer,
                              APP_TIMER_TICKS(LONG_PRESS_MS), NULL);
        break;
 
    case BTN_STATE_WAIT_SECOND:
        /* второй клик в окне => двойное нажатие */
        (void)app_timer_stop(m_click_timer);
        m_state = BTN_STATE_PRESSED;
        m_second_click = true;
        m_long_press_reported = false;
        (void)app_timer_start(m_hold_timer,
                                          APP_TIMER_TICKS(LONG_PRESS_MS), NULL);
        if (m_double_click_handler != NULL) {
            m_double_click_handler();
        }
        break;
 
    default:
        break;
    }
}
 
static void release_confirmed(void)
{
    switch (m_state) {
    case BTN_STATE_PRESSED:
        (void)app_timer_stop(m_hold_timer);
        if (m_second_click) {
            /* отпустили вторую половину двойного клика: новых кликов
             * не ждём, следующее нажатие будет первым */
            m_second_click = false;
            m_state = BTN_STATE_IDLE;
            return;
        }
        m_state = BTN_STATE_WAIT_SECOND;
        (void)app_timer_start(m_click_timer, APP_TIMER_TICKS(DOUBLE_CLICK_WINDOW_MS), NULL);
        break;
 
    case BTN_STATE_LONG:
        /* после длинного нажатия никаких кликов: самостоятельное
         * состояние, а не начало последовательности кликов */
        m_state = BTN_STATE_IDLE;
        if (m_long_press_reported && m_long_press_end_handler != NULL) {
            m_long_press_end_handler();
        }
        break;
 
    default:
        break;
    }
}
 
static void debounce_timeout_handler(void * p_context)
{
    (void)p_context;
 
    bool pressed = pin_is_pressed_raw();
    if (pressed == m_pressed) {
        return;/* дребезг закончился тем же уровнем */
    }
    m_pressed = pressed;
 
    if (pressed) {
        press_confirmed();
    } else {
        release_confirmed();
    }
}
 
static void hold_timeout_handler(void * p_context)
{
    (void)p_context;
 
    if (m_state != BTN_STATE_PRESSED) {
        return;
    }
    /* удержание длилось дольше LONG_PRESS_MS: это длинное нажатие,
     * клики по нему не порождаются */
    m_state = BTN_STATE_LONG;
    m_second_click = false;
 
    if (pin_is_pressed_raw() && m_long_press_start_handler != NULL) {
        m_long_press_reported = true;
        m_long_press_start_handler();
    }
}
 
static void click_timeout_handler(void * p_context)
{
    (void)p_context;
 
    if (m_state != BTN_STATE_WAIT_SECOND) {
        return;
    }
    m_state = BTN_STATE_IDLE;
 
    if (!pin_is_pressed_raw() && m_single_click_handler != NULL) {
        m_single_click_handler();
    }
}
 
static void gpiote_handler(nrfx_gpiote_pin_t pin, nrf_gpiote_polarity_t action)
{
    (void)pin;
    (void)action;
 
    (void)app_timer_stop(m_debounce_timer);
    (void)app_timer_start(m_debounce_timer,
                          APP_TIMER_TICKS(BUTTON_DEBOUNCE_MS), NULL);
}
 
void button_init(void)
{
    if (!nrfx_gpiote_is_init()) {
        APP_ERROR_CHECK(nrfx_gpiote_init());
    }
 
    nrfx_gpiote_in_config_t cfg = NRFX_GPIOTE_CONFIG_IN_SENSE_TOGGLE(true);
    cfg.pull = NRF_GPIO_PIN_PULLUP;
 
    APP_ERROR_CHECK(nrfx_gpiote_in_init(BUTTON_PIN, &cfg, gpiote_handler));
    nrfx_gpiote_in_event_enable(BUTTON_PIN, true);
 
    APP_ERROR_CHECK(app_timer_create(&m_debounce_timer,
                                     APP_TIMER_MODE_SINGLE_SHOT,
                                     debounce_timeout_handler));
    APP_ERROR_CHECK(app_timer_create(&m_hold_timer,
                                     APP_TIMER_MODE_SINGLE_SHOT,
                                     hold_timeout_handler));
    APP_ERROR_CHECK(app_timer_create(&m_click_timer,
                                     APP_TIMER_MODE_SINGLE_SHOT,
                                     click_timeout_handler));
 
    m_pressed = pin_is_pressed_raw();
    m_state = BTN_STATE_IDLE;
    m_second_click = false;
}
 
bool button_is_pressed(void)
{
    return m_pressed;
}

void button_set_double_click_handler(button_double_click_handler_t handler)
{
    m_double_click_handler = handler;
}
 
void button_set_single_click_handler(button_single_click_handler_t handler)
{
    m_single_click_handler = handler;
}
 
void button_set_long_press_handlers(button_long_press_handler_t on_start,
                                    button_long_press_handler_t on_end)
{
    m_long_press_start_handler = on_start;
    m_long_press_end_handler = on_end;
}
