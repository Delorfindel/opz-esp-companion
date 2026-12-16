// Board services: display panel and battery voltage.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif

esp_err_t display_init(void);
// Sends rows [y0, y1) of a full-width host-order RGB565 framebuffer (stride = width pixels).
// Range is widened to even start / even end (RM67162). Blocks until the data is in the panel.
esp_err_t display_flush_rows(int y0, int y1, const uint16_t* fb, int width);
// Even-aligned strip, fb starts at its first row.
esp_err_t display_strip(int y, int rows, const uint16_t* fb);
// Rectangle from a full panel framebuffer, exclusive right and bottom edges.
esp_err_t display_rect(int x0, int y0, int x1, int y1, const uint16_t* fb);
esp_err_t display_set_brightness(uint8_t level);

esp_err_t battery_init(void);
// Battery voltage in millivolts, or -1 if unavailable.
int battery_millivolts(void);

#ifdef __cplusplus
}
#endif
