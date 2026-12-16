// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstring>
#include "esp_partition.h"
#include "esp_log.h"
#include "opz/companion.h"
extern "C" {
#include "miniz.h"
}

// Single engine task. Each snapshot occupies 16 sector-aligned patterns.
// Keep the edited pattern in RAM, so playing notes and turning knobs do not
// erase flash. Write back changed sectors only when editing another pattern.
class FlashBank final : public opz::StreamingBank {
  static constexpr size_t sector = 4096;
  static constexpr size_t stride = (opz::kPatternSize + sector - 1) / sector * sector;
  static constexpr size_t slot = stride * opz::kPatterns;
  const esp_partition_t* partition = nullptr;
  esp_partition_mmap_handle_t mapping{};
  const uint8_t* base = nullptr;
  size_t live = 0, incoming = 0, written = 0, consumed = 0;
  int cached = -1;
  uint8_t pattern[opz::kPatternSize];
  uint8_t page[sector];
  uint8_t window[TINFL_LZ_DICT_SIZE];
  tinfl_decompressor inflater{};

  bool store(size_t at, const uint8_t* data, size_t n) {
    if (!memcmp(base + at, data, n)) return true;
    if (esp_partition_erase_range(partition, at, sector) != ESP_OK ||
        esp_partition_write(partition, at, data, n) != ESP_OK) return false;
    return !memcmp(base + at, data, n);
  }

  bool stage(const uint8_t* src, size_t n) {
    if (written + n > opz::kBankSize) return false;
    while (n) {
      const size_t p = written / opz::kPatternSize, pos = written % opz::kPatternSize;
      const size_t used = pos % sector;
      const size_t take = std::min(n, std::min(sector - used, opz::kPatternSize - pos));
      memcpy(page + used, src, take);
      if (used + take == sector || pos + take == opz::kPatternSize) {
        if (!store(incoming + p * stride + pos - used, page, used + take)) return false;
      }
      src += take;
      written += take;
      n -= take;
    }
    return true;
  }

 public:
  bool init() {
    partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "banks");
    const void* ptr = nullptr;
    if (!partition || partition->size < 2 * slot ||
        esp_partition_mmap(partition, 0, partition->size, ESP_PARTITION_MMAP_DATA, &ptr, &mapping) != ESP_OK)
      return false;
    base = static_cast<const uint8_t*>(ptr);
    return true;
  }

  const uint8_t* read(int p) const override {
    return p == cached ? pattern : base + live + p * stride;
  }

  uint8_t* edit(int p) override {
    if (p != cached) {
      if (cached >= 0) {
        for (size_t i = 0; i < sizeof pattern; i += sector) {
          // A failed eviction cannot safely discard edits. Reboot and resync.
          ESP_ERROR_CHECK(store(live + cached * stride + i, pattern + i,
                                std::min(sector, sizeof pattern - i)) ? ESP_OK : ESP_FAIL);
        }
      }
      memcpy(pattern, read(p), sizeof pattern);
      cached = p;
    }
    return pattern;
  }

  bool append(size_t offset, const uint8_t* src, size_t n, bool final) override {
    if (!offset) {
      tinfl_init(&inflater);
      written = consumed = 0;
      incoming = live + slot;
      if (incoming + slot > partition->size) incoming = 0;
      memset(window, 0, sizeof window);
    }
    if (consumed != offset) return false;
    for (;;) {
      const size_t pos = written % sizeof window;
      size_t in = n, out = sizeof window - pos;
      // Always require actual input, including the Adler trailer. Never let
      // miniz pad a truncated final packet with synthetic zero bytes.
      const auto status = tinfl_decompress(&inflater, src, &in, window, window + pos, &out,
                                          TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_HAS_MORE_INPUT);
      if (status < 0 || !stage(window + pos, out)) return false;
      consumed += in;
      src += in;
      n -= in;
      if (status == TINFL_STATUS_NEEDS_MORE_INPUT) return !final && !n;
      if (status == TINFL_STATUS_DONE) {
        if (!final || n || written != opz::kBankSize) return false;
        live = incoming;
        cached = -1;
        ESP_LOGI("bank", "verified %u bytes from %u compressed", unsigned(written), unsigned(consumed));
        return true;
      }
      if (!in && !out) return false;
    }
  }
};
