// SPDX-License-Identifier: MIT
// Optional bench test. Runs before BLE starts, so fixture traffic cannot reach the instrument.
#pragma once

extern const char fixture[] asm("_binary_statesync_vector_opz_hex_start");

static bool replay(opz::Companion& engine) {
  engine.setLinkState(opz::LinkState::Linked, 0);
  uint8_t bytes[opz::kSysexMax];
  const auto& state = engine.state();
  const auto started = esp_timer_get_time();
  for (int pass = 0; pass < 2; ++pass) {
    for (const char* line = fixture; *line;) {
      const char* end = strchr(line, '\n');
      if (!end) end = line + strlen(line);
      if (*line == 'f') {
        size_t n = 0;
        while (line + 1 < end) {
          auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
          if (n == sizeof bytes) return false;
          bytes[n++] = digit(line[0]) * 16 + digit(line[1]);
          line += 2;
        }
        if (n < 7) return false;
        if (pass && bytes[5] == 0x0A) bytes[n - 2] ^= 1;
        engine.onMidiBytes(bytes, n, nowSec());
      }
      line = *end ? end + 1 : end;
    }
    ESP_LOGI(TAG, "replay %d: parts %u banks %u global %d elapsed %lld us", pass,
             unsigned(state.stats.partsReceived), unsigned(state.stats.banksReceived),
             state.global.valid, esp_timer_get_time() - started);
    if (!state.bankValid || state.stats.banksReceived != 1 || !state.global.valid ||
        !state.bank.patternInUse(0) || state.bank.brief(0, 0, 0).low != 53) return false;
    if (!pass) {
      // Write every pattern, forcing cache eviction. A corrupt second transfer
      // must preserve every edit, including the one still resident in RAM.
      auto view = state.bank;
      for (int p = 0; p < 16; ++p) {
        uint8_t sound[opz::kSoundParams] = {static_cast<uint8_t>(p + 1)};
        view.setSound(p, 0, sound);
      }
    }
    for (int p = 0; p < 16; ++p) {
      uint8_t sound[opz::kSoundParams];
      state.bank.sound(p, 0, sound);
      if (sound[0] != p + 1) return false;
    }
  }
  engine.setLinkState(opz::LinkState::Idle, nowSec());
  return true;
}
