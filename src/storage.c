#include "storage.h"
 
#include "fds.h"
#include "app_error.h"
#include "nrf_log.h"
 
#define STORAGE_FILE_ID     0x2026
#define STORAGE_REC_KEY     0x2027
#define STORAGE_PALETTE_KEY 0x2028
 
#define STORAGE_MAGIC 0x48535636u // "HSV6" в ASCII
#define STORAGE_MAGIC_PAL 0x50414C38u /*"PAL8"*/

typedef struct {
    uint32_t    magic;
    hsv_color_t color;
} storage_color_t;

typedef struct {
    uint32_t magic;
    uint8_t count;
    palette_entry_t entries[STORAGE_PALETTE_MAX];
} storage_palette_t;

static storage_color_t m_write_buf;
static storage_palette_t m_palette_buf;

static bool              m_fds_ready;

static fds_record_desc_t m_desc;
static bool              m_have_record;

static fds_record_desc_t m_palette_desc;//палитра (WS8)
static bool              m_have_palette_record;
 
static void fds_evt_handler(fds_evt_t const * p_evt)
{
    switch (p_evt->id) {
    case FDS_EVT_INIT:
        APP_ERROR_CHECK_BOOL(p_evt->result == NRF_SUCCESS);
        m_fds_ready = true;
        break;
 
    case FDS_EVT_WRITE:
    case FDS_EVT_UPDATE:
        NRF_LOG_INFO("Storage: color saved (result %u)", p_evt->result);
        break;
 
    default:
        break;
    }
}
 
bool storage_init(void)
{
    ret_code_t rc;

    rc = fds_register(fds_evt_handler);
    if (rc != NRF_SUCCESS) {
        NRF_LOG_ERROR("fds_register failed: %u", rc);
        return false;
    }
 
    rc = fds_init();
    if (rc != NRF_SUCCESS) {
        NRF_LOG_ERROR("fds_init failed: %u", rc);
        return false;
    }
 
    return m_fds_ready;
}
 
bool storage_load(hsv_color_t * p_color)
{
    fds_flash_record_t flash_record;
    fds_find_token_t   token = {0};
    storage_color_t const * p_stored;
    bool ok = false;
 
    if (fds_record_find(STORAGE_FILE_ID, STORAGE_REC_KEY,
                        &m_desc, &token) != NRF_SUCCESS) {
        return false;//1й запуск
    }
    m_have_record = true;
 
    if (fds_record_open(&m_desc, &flash_record) != NRF_SUCCESS) {
        return false;
    }
 
    p_stored = (storage_color_t const *)flash_record.p_data;
    if (p_stored->magic == STORAGE_MAGIC) {
        *p_color = p_stored->color;
        ok = true;
    }
    (void)fds_record_close(&m_desc);
 
    return ok;
}
 
bool storage_save(const hsv_color_t * p_color)
{
    fds_record_t record = {
        .file_id         = STORAGE_FILE_ID,
        .key             = STORAGE_REC_KEY,
        .data.p_data     = &m_write_buf,
        .data.length_words = sizeof(m_write_buf) / sizeof(uint32_t),
    };
 
    m_write_buf.magic = STORAGE_MAGIC;
    m_write_buf.color = *p_color;
 
    ret_code_t rc;
    if (m_have_record) {
        rc = fds_record_update(&m_desc, &record);
    } else {
        rc = fds_record_write(&m_desc, &record);
        if (rc == NRF_SUCCESS) {
            m_have_record = true;
        }
    }
 
    if (rc != NRF_SUCCESS) {
        NRF_LOG_WARNING("Storage: save failed: %u", rc);
        return false;
    }
    return true;
}

bool storage_palette_load(palette_entry_t * p_entries, uint8_t * p_count)
{
    fds_flash_record_t        flash_record;
    fds_find_token_t          token = {0};
    storage_palette_t const * p_stored;
    bool                      ok = false;
 
    /* первого запуска палитра ещё не записана - это не ошибка */
    if (fds_record_find(STORAGE_FILE_ID, STORAGE_PALETTE_KEY,
                        &m_palette_desc, &token) != NRF_SUCCESS) {
        return false;
    }
    m_have_palette_record = true;
 
    if (fds_record_open(&m_palette_desc, &flash_record) != NRF_SUCCESS) {
        return false;
    }
 
    p_stored = (storage_palette_t const *)flash_record.p_data;
    if ((p_stored->magic == STORAGE_MAGIC_PAL) &&
        (p_stored->count > 0) &&
        (p_stored->count <= STORAGE_PALETTE_MAX)) {
        memcpy(p_entries, p_stored->entries,
               p_stored->count * sizeof(palette_entry_t));
        *p_count = p_stored->count;
        ok = true;
    }
    (void)fds_record_close(&m_palette_desc);
 
    return ok;
}

bool storage_palette_save(const palette_entry_t * p_entries, uint8_t count)
{
    if ((p_entries == NULL) || (count > STORAGE_PALETTE_MAX)) {
        return false;
    }
 
    /* пишем всегда все 10 слотов: размер записи во flash постоянный,
     * валидны первые count записей */
    m_palette_buf.magic = STORAGE_MAGIC_PAL;
    m_palette_buf.count = count;
    memcpy(m_palette_buf.entries, p_entries,
           STORAGE_PALETTE_MAX * sizeof(palette_entry_t));
 
    fds_record_t record = {
        .file_id           = STORAGE_FILE_ID,
        .key               = STORAGE_PALETTE_KEY,
        .data.p_data       = &m_palette_buf,
        .data.length_words = sizeof(m_palette_buf) / sizeof(uint32_t),
    };
 
    ret_code_t rc;
    if (m_have_palette_record) {
        rc = fds_record_update(&m_palette_desc, &record);
    } else {
        rc = fds_record_write(&m_palette_desc, &record);
        if (rc == NRF_SUCCESS) {
            m_have_palette_record = true;
        }
    }
 
    if (rc != NRF_SUCCESS) {
        NRF_LOG_WARNING("Storage: palette save failed: %u", rc);
        return false;
    }
    return true;
}
