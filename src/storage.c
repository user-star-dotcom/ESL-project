#include "storage.h"
 
#include "fds.h"
#include "app_error.h"
#include "nrf_log.h"
 
#define STORAGE_FILE_ID     0x2026
#define STORAGE_REC_KEY     0x2027
 
#define STORAGE_MAGIC       0x48535636u // "HSV6" в ASCII

typedef struct {
    uint32_t    magic;
    hsv_color_t color;
} storage_color_t;
 
static storage_color_t m_write_buf;
 
static bool              m_fds_ready;

static fds_record_desc_t m_desc;
static bool              m_have_record;
 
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
