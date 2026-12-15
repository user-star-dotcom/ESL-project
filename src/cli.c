#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "app_error.h"
#include "app_util.h"
#include "app_usbd.h"
#include "app_usbd_cdc_acm.h"

#include "nrf_log.h"

#include "cli.h"
#include "hsv.h"

#include "palette.h"

#define CDC_ACM_COMM_INTERFACE  2
#define CDC_ACM_COMM_EPIN       NRF_DRV_USBD_EPIN3

#define CDC_ACM_DATA_INTERFACE  3
#define CDC_ACM_DATA_EPIN       NRF_DRV_USBD_EPIN4
#define CDC_ACM_DATA_EPOUT      NRF_DRV_USBD_EPOUT4

static void cli_execute_line(void);/////

static void cli_usb_ev_handler(app_usbd_class_inst_t const * p_inst,
                               app_usbd_cdc_acm_user_event_t event);


APP_USBD_CDC_ACM_GLOBAL_DEF(m_cli_cdc_acm,
                            cli_usb_ev_handler,
                            CDC_ACM_COMM_INTERFACE,
                            CDC_ACM_DATA_INTERFACE,
                            CDC_ACM_COMM_EPIN,
                            CDC_ACM_DATA_EPIN,
                            CDC_ACM_DATA_EPOUT,
                            APP_USBD_CDC_COMM_PROTOCOL_NONE);


static cli_color_changed_handler_t m_color_changed_handler;

void cli_set_color_changed_handler(cli_color_changed_handler_t handler)
{
    m_color_changed_handler = handler;
}
 
static void cli_notify_color_changed(void)//++ws8
{
    if (m_color_changed_handler != NULL) {
        m_color_changed_handler();
    }
}

#define CLI_READ_SIZE           1
#define CLI_LINE_BUFFER_SIZE    64
#define CLI_TX_FIFO_SIZE        512
#define CLI_TX_STAGING_SIZE     64
#define CLI_PRINTF_BUFFER_SIZE 96

#define CLI_NAME_BUFFER_SIZE (PALETTE_NAME_MAX_LEN + 1)

static char m_rx_buffer[CLI_READ_SIZE];

static char   m_line[CLI_LINE_BUFFER_SIZE];
static size_t m_line_len;

static bool m_skip_lf;

static char        m_tx_fifo[CLI_TX_FIFO_SIZE];
static volatile size_t m_tx_fifo_head;
static volatile size_t m_tx_fifo_tail;
static bool        m_tx_busy;
static char        m_tx_stage[CLI_TX_STAGING_SIZE];

static const char m_cli_prompt[] = "> ";

static void tx_fifo_reset(void)
{
    m_tx_fifo_head = 0;
    m_tx_fifo_tail = 0;
    m_tx_busy = false;
}

static void tx_fifo_put(const char * p_data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        size_t next = (m_tx_fifo_head + 1) % CLI_TX_FIFO_SIZE;
        if (next == m_tx_fifo_tail) {
            return;
        }
        m_tx_fifo[m_tx_fifo_head] = p_data[i];
        m_tx_fifo_head = next;
    }
}

static size_t tx_fifo_get(char * p_dst, size_t max_len)
{
    size_t len = 0;
    while ((len < max_len) && (m_tx_fifo_tail != m_tx_fifo_head)) {
        p_dst[len++] = m_tx_fifo[m_tx_fifo_tail];
        m_tx_fifo_tail = (m_tx_fifo_tail + 1) % CLI_TX_FIFO_SIZE;
    }
    return len;
}

static void tx_try_flush(void)//o
{
    if (m_tx_busy) {
        return;
    }

    size_t len = tx_fifo_get(m_tx_stage, sizeof(m_tx_stage));
    if (len == 0) {
        return;
    }

    m_tx_busy = true;
    ret_code_t ret = app_usbd_cdc_acm_write(&m_cli_cdc_acm,
                                            m_tx_stage,
                                            len);
    if (ret != NRF_SUCCESS) {
        tx_fifo_reset();
    }
}

static void cli_print(const char * p_str, size_t len)
{
    tx_fifo_put(p_str, len);
    tx_try_flush();
}

static void cli_print_str(const char * p_str)
{
    cli_print(p_str, strlen(p_str));
}

static void cli_print_prompt(void)
{
    cli_print(m_cli_prompt, sizeof(m_cli_prompt) - 1);
}


static char * cli_next_token(char ** p_cursor)//
{
    char * s = *p_cursor;

    while ((*s == ' ') || (*s == '\t')) {
        s++;
    }
    if (*s == '\0') {
        *p_cursor = s;
        return NULL;
    }

    char * tok = s;
    while ((*s != '\0') && (*s != ' ') && (*s != '\t')) {
        s++;
    }
    if (*s != '\0') {
        *s = '\0';
        s++;
    }
    *p_cursor = s;
    return tok;
}

static bool cli_parse_long(const char * p_str, long * p_value)
{
    char * end = NULL;
    long   value = strtol(p_str, &end, 10);

    if ((end == p_str) || (*end != '\0')) {
        return false;
    }
    *p_value = value;
    return true;
}

static void cli_print_unknown(void)//
{
    cli_print_str("Unknown command\r\n");
    NRF_LOG_INFO("CLI: unknown command");
}

static void cli_print_help(void)
{
    cli_print_str("Supported commands:\r\n");
    cli_print_str("RGB <red> <green> <blue> - set color (0..255)\r\n");
    cli_print_str("HSV <hue> <saturation> <value> - set color in HSV\r\n");
    cli_print_str("  (H: 0..360, S and V: 0..100)\r\n");
    cli_print_str("add_rgb_color <r> <g> <b> <name> - save color by name\r\n");
    cli_print_str("add_hsv_color <h> <s> <v> <name> - save color by name\r\n");
    cli_print_str("add_current_color <name> - save current color\r\n");
    cli_print_str("del_color <name> - delete saved color\r\n");
    cli_print_str("apply_color <name> - apply saved color\r\n");
    cli_print_str("list_colors - list all saved colors\r\n");
    cli_print_str("help - print information about supported commands\r\n");
}

static void cli_handle_rgb(char * p_args)//
{
    char * tokens[3];
    char * cursor = p_args;

    for (size_t i = 0; i < 3; i++) {
        tokens[i] = cli_next_token(&cursor);
        if (tokens[i] == NULL) {
            cli_print_unknown();
            return;
        }
    }
    if (cli_next_token(&cursor) != NULL) {
        cli_print_unknown();
        return;
    }

    long r, g, b;
    if (!cli_parse_long(tokens[0], &r) ||
        !cli_parse_long(tokens[1], &g) ||
        !cli_parse_long(tokens[2], &b) ||
        (r < 0) || (r > 255) || (g < 0) || (g > 255) ||
        (b < 0) || (b > 255))
    {
        cli_print_unknown();
        return;
    }

    hsv_set_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);

    static char msg[64];
    (void)snprintf(msg, sizeof(msg),
                   "Color set to R=%ld G=%ld B=%ld\r\n", r, g, b);
    cli_print_str(msg);

    NRF_LOG_INFO("CLI RGB: %u %u %u", (uint32_t)r, (uint32_t)g, (uint32_t)b);

    cli_notify_color_changed();//++
}

static void cli_handle_hsv(char * p_args)
{
    char * tokens[3];
    char * cursor = p_args;

    for (size_t i = 0; i < 3; i++) {
        tokens[i] = cli_next_token(&cursor);
        if (tokens[i] == NULL) {
            cli_print_unknown();
            return;
        }
    }
    if (cli_next_token(&cursor) != NULL) {
        cli_print_unknown();
        return;
    }

    long h, s, v;
    if (!cli_parse_long(tokens[0], &h) ||
        !cli_parse_long(tokens[1], &s) ||
        !cli_parse_long(tokens[2], &v) ||
        (h < 0) || (h > 360) || (s < 0) || (s > 100) ||
        (v < 0) || (v > 100))
    {
        cli_print_unknown();
        return;
    }

    hsv_color_t color = {
        .h = (float)h,
        .s = (float)s,
        .v = (float)v,
    };
    hsv_set_color(&color);

    static char msg[64];
    (void)snprintf(msg, sizeof(msg),
                   "Color set to H=%ld S=%ld V=%ld\r\n", h, s, v);
    cli_print_str(msg);

    NRF_LOG_INFO("CLI HSV: %u %u %u", (uint32_t)h, (uint32_t)s, (uint32_t)v);

    cli_notify_color_changed();//++
}

static void cli_handle_help(char * p_args)
{
    if (cli_next_token(&p_args) != NULL) {
        cli_print_unknown();
        return;
    }
    cli_print_help();
}

// from here 
static void cli_rx_char(char ch)//o
{
    if (m_skip_lf) {
        m_skip_lf = false;
        if (ch == '\n') {
            return;
        }
    }

    switch (ch) {
    case '\r':
    case '\n':
        m_skip_lf = (ch == '\r');
        cli_print_str("\r\n");
        cli_execute_line();
        m_line_len = 0;
        cli_print_prompt();
        break;

    case '\b':/* backspace */
    case 0x7f:/* delete */
        if (m_line_len > 0) {
            m_line_len--;
            cli_print_str("\b \b");
        }
        break;

    default:
        if ((ch >= 0x20) && (ch < 0x7f)) {
            if (m_line_len < (CLI_LINE_BUFFER_SIZE - 1)) {
                m_line[m_line_len++] = ch;
                cli_print(&ch, 1);/* echo */
            }
        }
        break;
    }
}

static void cli_usb_ev_handler(app_usbd_class_inst_t const * p_inst,
                               app_usbd_cdc_acm_user_event_t event)//no u
{
    ret_code_t ret;
    (void)p_inst;

    switch (event) {
    case APP_USBD_CDC_ACM_USER_EVT_PORT_OPEN:
    {
        m_line_len = 0;
        m_skip_lf = false;
        tx_fifo_reset();
        cli_print_str("ESL CLI. Type help for supported commands.\r\n");
        cli_print_prompt();

        ret = app_usbd_cdc_acm_read(&m_cli_cdc_acm,
                                    m_rx_buffer,
                                    CLI_READ_SIZE);
        UNUSED_VARIABLE(ret);
        NRF_LOG_INFO("CLI port opened");
        break;
    }

    case APP_USBD_CDC_ACM_USER_EVT_PORT_CLOSE:
        tx_fifo_reset();
        NRF_LOG_INFO("CLI port closed");
        break;

    case APP_USBD_CDC_ACM_USER_EVT_TX_DONE:
        m_tx_busy = false;
        tx_try_flush();
        break;

    case APP_USBD_CDC_ACM_USER_EVT_RX_DONE:
        do {
            cli_rx_char(m_rx_buffer[0]);
            ret = app_usbd_cdc_acm_read(&m_cli_cdc_acm,
                                        m_rx_buffer,
                                        CLI_READ_SIZE);
        } while (ret == NRF_SUCCESS);
        break;

    default:
        break;
    }
}

void cli_init(void)//
{
    app_usbd_class_inst_t const * class_cdc_acm =
        app_usbd_cdc_acm_class_inst_get(&m_cli_cdc_acm);

    ret_code_t ret = app_usbd_class_append(class_cdc_acm);
    APP_ERROR_CHECK(ret);
}

static bool cli_parse_name(char * p_token, char * p_out, size_t max_len)
{
    size_t len = strlen(p_token);
 
    if ((len == 0) || (len >= max_len)) {
        return false;
    }
    memcpy(p_out, p_token, len + 1);
    return true;
}

static void cli_handle_add_rgb(char * p_args)
{
    char * tokens[4];
    char * cursor = p_args;
    for (size_t i = 0; i < 4; i++) {
        tokens[i] = cli_next_token(&cursor);
        if (tokens[i] == NULL) {
            cli_print_unknown();
            return;
        }
    }
    if (cli_next_token(&cursor) != NULL) {
        cli_print_unknown();
        return;
    }
 
    long r_, g, b;
    if (!cli_parse_long(tokens[0], &r_) ||
        !cli_parse_long(tokens[1], &g) ||
        !cli_parse_long(tokens[2], &b) ||
        (r_ < 0) || (r_ > 255) || (g < 0) || (g > 255) ||
        (b < 0) || (b > 255))
    {
        cli_print_unknown();
        return;
    }
 
    char name[CLI_NAME_BUFFER_SIZE];
    if (!cli_parse_name(tokens[3], name, sizeof(name))) {
        cli_print_str("Bad color name (max 15 chars)\r\n");
        return;
    }
 
    hsv_color_t color;
    hsv_from_rgb((uint8_t)r_, (uint8_t)g, (uint8_t)b, &color);
 
    if (!palette_add(name, &color)) {
        cli_print_str("Palette full\r\n");
        return;
    }
 
    static char msg[64];
    (void)snprintf(msg, sizeof(msg), "Color '%s' added\r\n", name);
    cli_print_str(msg);
 
    NRF_LOG_INFO("CLI add_rgb_color: %s", NRF_LOG_PUSH(name));
}

//
static void cli_handle_add_hsv(char * p_args)
{
    char * tokens[4];
    char * cursor = p_args;
    for (size_t i = 0; i < 4; i++) {
        tokens[i] = cli_next_token(&cursor);
        if (tokens[i] == NULL) {
            cli_print_unknown();
            return;
        }
    }
    if (cli_next_token(&cursor) != NULL) {
        cli_print_unknown();
        return;
    }
 
    long h, s, v;
    if (!cli_parse_long(tokens[0], &h) ||
        !cli_parse_long(tokens[1], &s) ||
        !cli_parse_long(tokens[2], &v) ||
        (h < 0) || (h > 360) || (s < 0) || (s > 100) ||
        (v < 0) || (v > 100))
    {
        cli_print_unknown();
        return;
    }
 
    char name[CLI_NAME_BUFFER_SIZE];
    if (!cli_parse_name(tokens[3], name, sizeof(name))) {
        cli_print_str("Bad color name (max 15 chars)\r\n");
        return;
    }
 
    hsv_color_t color = { .h = (float)h, .s = (float)s, .v = (float)v };
    if (!palette_add(name, &color)) {
        cli_print_str("Palette full\r\n");
        return;
    }
 
    static char msg[64];
    (void)snprintf(msg, sizeof(msg), "Color '%s' added\r\n", name);
    cli_print_str(msg);
 
    NRF_LOG_INFO("CLI add_rgb_color: %s", NRF_LOG_PUSH(name));
}

//
static void cli_handle_add_current(char * p_args)
{
    char * name_tok = cli_next_token(&p_args);
    if ((name_tok == NULL) || (cli_next_token(&p_args) != NULL)) {
        cli_print_unknown();
        return;
    }
 
    char name[CLI_NAME_BUFFER_SIZE];
    if (!cli_parse_name(name_tok, name, sizeof(name))) {
        cli_print_str("Bad color name (max 15 chars)\r\n");
        return;
    }
 
    hsv_color_t color;
    hsv_get_color(&color);
 
    if (!palette_add(name, &color)) {
        cli_print_str("Palette full\r\n");
        return;
    }
    static char msg[64];
    (void)snprintf(msg, sizeof(msg), "Color '%s' added\r\n", name);
    cli_print_str(msg);
}
 
static void cli_handle_del(char * p_args)
{
    char * name_tok = cli_next_token(&p_args);
    if ((name_tok == NULL) || (cli_next_token(&p_args) != NULL)) {
        cli_print_unknown();
        return;
    }
 
    if (!palette_del(name_tok)) {
        cli_print_str("Color not found\r\n");
        return;
    }
 
    static char msg[64];
    (void)snprintf(msg, sizeof(msg), "Color '%s' deleted\r\n", name_tok);
    cli_print_str(msg);
}
 
static void cli_handle_apply(char * p_args)
{
    char * name_tok = cli_next_token(&p_args);
    if ((name_tok == NULL) || (cli_next_token(&p_args) != NULL)) {
        cli_print_unknown();
        return;
    }
 
    hsv_color_t color;
    if (!palette_find(name_tok, &color)) {
        cli_print_str("Color not found\r\n");
        return;
    }
 
    hsv_set_color(&color);
    cli_notify_color_changed();// цвет применён - сохраняем его
 
    static char msg[64];
    (void)snprintf(msg, sizeof(msg), "Color applied: %s\r\n", name_tok);
    cli_print_str(msg);
}

//listing clrs:

static void cli_handle_list(char * p_args)
{
    if (cli_next_token(&p_args) != NULL) {
        cli_print_unknown();
        return;
    }
 
    uint8_t count = palette_count();
 
    static char msg[64];
    (void)snprintf(msg, sizeof(msg), "Saved colors: %lu of %lu\r\n",
                   (uint32_t)count, (uint32_t)PALETTE_MAX_COLORS);
    cli_print_str(msg);
 
    for (uint8_t i = 0; i < count; i++) {
        const char * name;
        hsv_color_t  color;
        if (!palette_get(i, &name, &color)) {
            break;
        }
        (void)snprintf(msg, sizeof(msg), "  %s  H=%lu S=%lu V=%lu\r\n",
                       name,
                       (uint32_t)(color.h + 0.5f),
                       (uint32_t)(color.s + 0.5f),
                       (uint32_t)(color.v + 0.5f));
        cli_print_str(msg);
    }
}

//cli_execute_line()!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!


static void cli_execute_line(void)
{
    m_line[m_line_len] = '\0';

    if (m_line_len == 0) {
        return;
    }

    char * cursor = m_line;
    char * cmd = cli_next_token(&cursor);
    if (cmd == NULL) {
        return;
    }

    NRF_LOG_INFO("CLI: %s", NRF_LOG_PUSH(m_line));

    if (strcasecmp(cmd, "RGB") == 0) {
        cli_handle_rgb(cursor);
    } else if (strcasecmp(cmd, "HSV") == 0) {
        cli_handle_hsv(cursor);
    } else if (strcasecmp(cmd, "help") == 0) {
        cli_handle_help(cursor);
    } else if (strcasecmp(cmd, "add_rgb_color") == 0) {
        cli_handle_add_rgb(cursor);
    } else if (strcasecmp(cmd, "add_hsv_color") == 0) {
        cli_handle_add_hsv(cursor);
    } else if (strcasecmp(cmd, "add_current_color") == 0) {
        cli_handle_add_current(cursor);
    } else if (strcasecmp(cmd, "del_color") == 0) {
        cli_handle_del(cursor);
    } else if (strcasecmp(cmd, "apply_color") == 0) {
        cli_handle_apply(cursor);
    } else if (strcasecmp(cmd, "list_colors") == 0) {
        cli_handle_list(cursor);
    } else {
        cli_print_unknown();
    }
}

