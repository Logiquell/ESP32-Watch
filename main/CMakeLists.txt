idf_component_register(SRCS "main.c" "wifi_time.c" "battery.c" "screen.c" "rtc.c"
                            "face.c" "face_flip.c" "face_decimal.c" "face_24h.c" "face_nixie.c" "face_wander.c" "face_lazy.c" "face_edge.c" "face_segment.c" "lazy_text.c" "daylight.c" "dial.c" "lib_fixes.c" "pages.c" "page_info.c"
                            "page_settings.c" "settings.c" "imu.c" "raise.c"
                       INCLUDE_DIRS "."
                       # Ubuntu Medium TTF (Ubuntu Font Licence) shipped with LVGL; used by face_flip.c, face_nixie.c and dial.c
                       # nixie.bin: digit shapes for face_nixie.c, made by tools/nixie_gen.py
                       # segment.bin: digit shapes for face_segment.c, made by tools/segment_gen.py
                       EMBED_FILES "assets/nixie.bin" "assets/segment.bin" "../managed_components/lvgl__lvgl/examples/libs/tiny_ttf/Ubuntu-Medium.ttf")

# Replace faulty library functions, see lib_fixes.c
foreach(func lv_draw_sw_mask_cleanup esp_lcd_rgb_panel_register_event_callbacks)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${func}" "-u __wrap_${func}")
endforeach()
