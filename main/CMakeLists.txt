idf_component_register(SRCS "main.c" "wifi_time.c" "battery.c" "screen.c" "rtc.c"
                            "face.c" "face_lcd.c" "face_flip.c" "face_decimal.c" "face_24h.c" "face_nixie.c" "face_wander.c" "face_lazy.c" "lazy_text.c" "daylight.c" "dial.c" "lvgl_fix.c" "pages.c" "page_info.c"
                            "page_settings.c" "settings.c" "imu.c" "raise.c"
                       INCLUDE_DIRS "."
                       # Ubuntu Medium TTF (Ubuntu Font Licence) shipped with LVGL; used by face_flip.c, face_nixie.c and dial.c
                       # nixie.bin: tube images for face_nixie.c, drawn by tools/nixie_gen.py
                       EMBED_FILES "assets/nixie.bin" "../managed_components/lvgl__lvgl/examples/libs/tiny_ttf/Ubuntu-Medium.ttf")

# Skip LVGL's unsafe cache cleanup, see lvgl_fix.c
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=lv_draw_sw_mask_cleanup" "-u __wrap_lv_draw_sw_mask_cleanup")
