idf_component_register(SRCS "ble_midi_central.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES opz_core bt nvs_flash
                       PRIV_REQUIRES esp_timer)
