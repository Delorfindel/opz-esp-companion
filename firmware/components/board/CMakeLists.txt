idf_component_register(SRCS "display.c" "battery.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_lcd driver esp_driver_ledc esp_adc esp_timer
                       PRIV_REQUIRES espressif__esp_lcd_sh8601)
