idf_component_register(SRCS "main.c" "wifi_time.c" "battery.c" "screen.c" "rtc.c"
                            "face.c" "face_lcd.c" "face_flip.c" "face_decimal.c" "face_24h.c" "face_nixie.c" "dial.c" "pages.c" "page_info.c"
                            "page_settings.c" "settings.c" "imu.c" "raise.c"
                       INCLUDE_DIRS "."
                       # Ubuntu Medium TTF (Ubuntu Font Licence) shipped with LVGL; used by face_flip.c, face_nixie.c and dial.c
                       # nixie.bin: tube images for face_nixie.c, drawn by tools/nixie_gen.py
                       EMBED_FILES "assets/nixie.bin" "../managed_components/lvgl__lvgl/examples/libs/tiny_ttf/Ubuntu-Medium.ttf")
