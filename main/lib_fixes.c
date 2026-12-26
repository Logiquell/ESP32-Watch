/*
 * Workarounds for faults in the libraries, applied by the linker: calls to the functions below
 * go to the __wrap_ versions here instead (see CMakeLists.txt).
 */
#include "esp_err.h"
#include "esp_lcd_panel_rgb.h"

/*
 * Heap corruption by the board support package, at every start.
 *
 * It adds this SPI display with lvgl_port_add_disp_rgb(), which registers callbacks as if the
 * panel were an RGB one. That casts the driver's 76-byte sh8601_panel_t to a 320-byte
 * esp_rgb_panel_t and writes 20 bytes at offset 272, into whatever lies there on the heap.
 * There is no RGB panel here and the callbacks would never be called, so do nothing.
 */
esp_err_t __wrap_esp_lcd_rgb_panel_register_event_callbacks(esp_lcd_panel_handle_t panel,
                                                            const esp_lcd_rgb_panel_event_callbacks_t *callbacks,
                                                            void *user_ctx);

esp_err_t __wrap_esp_lcd_rgb_panel_register_event_callbacks(esp_lcd_panel_handle_t panel,
                                                            const esp_lcd_rgb_panel_event_callbacks_t *callbacks,
                                                            void *user_ctx)
{
    (void)panel;
    (void)callbacks;
    (void)user_ctx;
    return ESP_OK;
}

/*
 * Crash inside LVGL 9.5.0.
 *
 * At the end of every refresh LVGL frees and zeroes its cache of rounded-corner tables,
 * without taking the cache's lock or checking whether an entry is in use. A core dump showed
 * a drawing thread reading an entry that had been zeroed (LoadProhibited in get_next_line(),
 * lv_draw_sw_mask.c). How the refresh ended while a thread was still drawing is not known;
 * the heap corruption above may have played a part.
 *
 * The cache has a fixed number of small entries that are reused when no longer in use, so it
 * doesn't need this cleanup.
 */
void __wrap_lv_draw_sw_mask_cleanup(void);

void __wrap_lv_draw_sw_mask_cleanup(void) {}
