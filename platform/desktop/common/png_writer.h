// SPDX-License-Identifier: MIT
// Minimal PNG encoder (stored deflate blocks, RGB8) for screenshots. No external dependencies.
#pragma once
#include <cstdint>
#include <string>

namespace opz_desktop {

bool parseSize(const std::string& size, int& w, int& h);
int runCaptures(int argc, char** argv, int (*render)(const std::string& dir, int w, int h));

// Writes an RGB565 (host order) buffer as an RGB8 PNG; `scale` replicates pixels (>=1).
bool writePng565(const char* path, const uint16_t* px, int width, int height, int scale = 1);

}  // namespace opz_desktop
