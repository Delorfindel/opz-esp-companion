# Upstream sources and licenses

| Source | Revision | Reuse |
|---|---|---|
| [Galax-z](https://github.com/Luisga521/Galax-z/tree/cfc56d526447ea185f18a3a475e8c9661d2ad3cc) | `cfc56d526447ea185f18a3a475e8c9661d2ad3cc` | Primary C++ port reference for StateSync, bank, panel, playhead, inflate, parameter mappings, demo fixtures and bitmap glyphs. [MIT notice](../third_party/licenses/Galax-z-MIT.txt). |
| [OP-FREE](https://github.com/mutlisensor/op-free/tree/3f0cc557e2830b59571780fc94afc1150a065ead) | `3f0cc557e2830b59571780fc94afc1150a065ead` | Protocol research and underlying implementations. The virtual device ports the StateSync behavior and the fixed-Huffman bank compressor in `core/src/fake.ts`. [MIT notice](../third_party/licenses/OP-FREE-MIT.txt). |

Both references are reproduced locally with `make references`. `tools/import_fixtures.py` extracts frame transcripts and expected reads
from the pinned upstream recordings. The recorded demo itself originates from the OP-FREE fake. The virtual device
uses the recorded bank or its own generated bank and documents which behaviors are model assumptions.

Mark Adler's [puff](https://github.com/madler/zlib/tree/v1.3.1/contrib/puff) is the antecedent of Galax-z's
Swift inflater. This repository contains a C++ adaptation of the Swift implementation with its own API and
bounds checks. [puff notice](../third_party/licenses/puff-zlib.txt).

[doctest 2.4.11](https://github.com/doctest/doctest/tree/v2.4.11) is vendored for host tests.
[doctest MIT notice](../third_party/doctest/LICENSE.txt).

The firmware builds against [ESP-IDF v5.5.6](https://github.com/espressif/esp-idf/tree/v5.5.6) and
[Espressif's SH8601 driver 2.0.1](https://components.espressif.com/components/espressif/esp_lcd_sh8601/versions/2.0.1).
The driver and `cmake_utilities` versions and hashes are in `firmware/dependencies.lock`. These dependencies are
fetched separately with their license files. The panel settings follow the
[Waveshare 90° example](https://github.com/waveshareteam/ESP32-S3-AMOLED-1.91/tree/main/02_Example/ESP-IDF/03_LVGL_V8_Test/LVGL_Test_90).
The macOS window uses [SDL2](https://github.com/libsdl-org/SDL/tree/SDL2) via Homebrew.

Teenage Engineering product names and application screenshots are used as documentation references. The source
includes original screen artwork and the attributed Galax-z glyphs. Apart from the icons listed below, it contains no
Teenage Engineering visuals, fonts, or audio assets.

The AMOLED UI label and display atlases are generated from Inter at
[Google Fonts revision 97b86ff6](https://github.com/google/fonts/tree/97b86ff6f36da243cc5de16185f9e82eebec2970/ofl/inter).
They contain upper-case and numeric glyph coverage only. [Inter OFL notice](../third_party/licenses/Inter-OFL.txt).
To regenerate, run `python3 tools/bake_ui_font.py <Inter.ttf> ui/src/gfx/inter_atlas.inc` with Pillow.

The 16 track icons and 14 step-component icons in `ui/src/gfx/track_icons.inc` are extracted from the official OP-Z macOS app
(version 1.3.1, the `_trackIcons` and `_stepCompIcons` sprite arrays). They are (c) Teenage Engineering and are not covered by
this project's MIT licence. [Notice](../third_party/licenses/OP-Z-app-icons.txt). To regenerate, run
`python3 tools/bake_track_icons.py --export /Applications/OP-Z.app ui/src/gfx/track_icons.inc` with
UnityPy and Pillow.

The picture of the OP-Z in `docs/images/hero.png` is (c) Teenage Engineering too, and not covered by the MIT licence.
