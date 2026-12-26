idf_component_register(SRCS "main.c" "wifi_time.c" "battery.c" "screen.c" "rtc.c"
                            "face.c" "face_lcd.c" "face_flip.c" "face_decimal.c" "pages.c" "page_info.c"
                            "page_settings.c" "settings.c" "imu.c" "raise.c"
                       INCLUDE_DIRS "."
                       # Ubuntu Medium TTF (Ubuntu Font Licence) shipped with LVGL; used by face_flip.c and face_decimal.c
                       EMBED_FILES "../managed_components/lvgl__lvgl/examples/libs/tiny_ttf/Ubuntu-Medium.ttf")
