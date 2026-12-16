#include "board.h"
#include "board_config.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#ifdef BOARD_BAT_ADC_CH
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;

esp_err_t battery_init(void) {
  adc_oneshot_unit_init_cfg_t u = {.unit_id = BOARD_BAT_ADC_UNIT};
  esp_err_t e = adc_oneshot_new_unit(&u, &s_adc);
  if (e != ESP_OK) return e;
  adc_oneshot_chan_cfg_t c = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
  e = adc_oneshot_config_channel(s_adc, BOARD_BAT_ADC_CH, &c);
  if (e != ESP_OK) return e;
  adc_cali_curve_fitting_config_t cc = {
      .unit_id = BOARD_BAT_ADC_UNIT, .chan = BOARD_BAT_ADC_CH, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
  return adc_cali_create_scheme_curve_fitting(&cc, &s_cali);
}

int battery_millivolts(void) {
  int raw = 0, mv = 0;
  if (!s_adc || !s_cali) return -1;
  if (adc_oneshot_read(s_adc, BOARD_BAT_ADC_CH, &raw) != ESP_OK) return -1;
  if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) return -1;
  return (int)(mv * BOARD_BAT_DIVIDER);
}
#else
esp_err_t battery_init(void) { return ESP_ERR_NOT_SUPPORTED; }
int battery_millivolts(void) { return -1; }
#endif
