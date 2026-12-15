#include "palette.h"
 
#include <string.h>
 
#include "nrf_log.h"
 
static palette_entry_t m_entries[PALETTE_MAX_COLORS];
static uint8_t         m_count;
static bool            m_dirty;
 
static int8_t find_index(const char * p_name)
{
    for (uint8_t i = 0; i < m_count; i++) {
        if (strcmp(m_entries[i].name, p_name) == 0) {
            return (int8_t)i;
        }
    }
    return -1;
}
 
bool palette_init(void)
{
    m_count = 0;
    m_dirty = false;
 
    uint8_t stored = 0;
    if (storage_palette_load(m_entries, &stored)) {
        m_count = stored;
    }
 
    NRF_LOG_INFO("Palette: %u color(s) loaded", (uint32_t)m_count);
    return true;
}
 
bool palette_add(const char * p_name, const hsv_color_t * p_color)
{
    if ((p_name == NULL) || (p_color == NULL)) {
        return false;
    }
 
    int8_t idx = find_index(p_name);
    if (idx >= 0) {
        //имя уже есть: обнвл цвет
        m_entries[idx].color = *p_color;
        m_dirty = true;
        return true;
    }
    if (m_count >= PALETTE_MAX_COLORS) {
        NRF_LOG_WARNING("Palette full");
        return false;
    }
 
    palette_entry_t * p_e = &m_entries[m_count];
    strncpy(p_e->name, p_name, sizeof(p_e->name) - 1);
    p_e->name[sizeof(p_e->name) - 1] = '\0';
    p_e->color = *p_color;
    m_count++;
    m_dirty = true;
    return true;
}



bool palette_del(const char * p_name)
{
    int8_t idx = find_index(p_name);
    if (idx < 0) {
        return false;
    }
 
    /* удаляем перестановкой: последний элемент встаёт на место удалённого */
    m_entries[idx] = m_entries[m_count - 1];
    m_count--;
    m_dirty = true;
    return true;
}
 
bool palette_find(const char * p_name, hsv_color_t * p_color)
{
    int8_t idx = find_index(p_name);
    if (idx < 0) {
        return false;
    }
    *p_color = m_entries[idx].color;
    return true;
}
 
uint8_t palette_count(void)
{
    return m_count;
}
 
bool palette_get(uint8_t index, const char ** p_name, hsv_color_t * p_color)
{
    if (index >= m_count) {
        return false;
    }
    *p_name  = m_entries[index].name;
    *p_color = m_entries[index].color;
    return true;
}
 
void palette_flush(void)
{
    if (!m_dirty) {
        return;
    }
    /* при ошибке флаг остаётся - повторим попытку на следующей итерации */
    m_dirty = !storage_palette_save(m_entries, m_count);
    if (!m_dirty) {
        NRF_LOG_INFO("Palette saved: %u color(s)", (uint32_t)m_count);
    }
}
