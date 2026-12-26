/*
 * Workaround for a crash inside LVGL 9.5.0.
 *
 * At the end of every refresh LVGL frees and zeroes its cache of rounded-corner tables,
 * without taking the cache's lock or checking whether an entry is in use. A core dump showed
 * a drawing thread reading an entry that had been zeroed (LoadProhibited in get_next_line(),
 * lv_draw_sw_mask.c). How the refresh ended while a thread was still drawing is not known.
 *
 * The cache has a fixed number of small entries that are reused when no longer in use, so it
 * doesn't need this cleanup. The linker sends the call here instead (see CMakeLists.txt).
 */
void __wrap_lv_draw_sw_mask_cleanup(void);

void __wrap_lv_draw_sw_mask_cleanup(void) {}
