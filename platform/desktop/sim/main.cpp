// SPDX-License-Identifier: MIT
// opz_sim: the desktop simulator. The window shows exactly the device framebuffer (536x240 RGB565 by default);
// the keyboard drives the VIRTUAL OP-Z (not the UI): the Companion and UI only see what the virtual unit says.
//
//   opz_sim [--size WxH] [--scale X] [--mtu N] [--mode ble|plain] [--seed N] [--faults P] [--speed X]
//           [--bank recorded] [--scenario FILE]
//           [--headless-frames N --out DIR [--every K]]     no window: run N frames of virtual time, dump PNGs
//   opz_sim --usb [--size WxH] [--scale X]                  real OP-Z connected to the Mac
//   opz_sim --usb-check SECONDS                            live StateSync check without a window
//
// Keys (physical QWERTY positions, by scancode; on AZERTY the labels differ):
//   1 2 3 4 5 6 7 8 9 0 - =   select track 1..12          Q W E R   select track 13..16
//   Alt + the same keys       hold step 1..16 while down   (OP-Z step keys)
//   Left/Right                focus encoder 1..4           Up/Down   turn the focused encoder (hold Ctrl: fine)
//   A S D F / Z X C V         turn encoder 1..4 up / down
//   Tab page+1 (0-3)          Left Shift = SHIFT key held  Space play/stop     Backspace record on/off
//   hold M mixer, P project, T tempo, K track key, J screen key
//   B link drop / reconnect   G cycle mute of selected track (off, audio, mute)
//   N note on selected track  [ ] pattern -/+              ; ' project -/+     F2 F3 tempo -/+5
//   F5 packet faults 1% on/off   F6 replace pattern (host refetches)   F7 lose one edit (timestamp gap)
//   F8 random mixer level for the selected track           Esc / window close: quit
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <string>
#include <thread>

#include "png_writer.h"
#include "session.h"
#include "opz/outgoing.h"
#include "ui/model.h"

#include <SDL.h>

#ifdef __APPLE__
#include "usb_midi.h"
#endif

using namespace opz::sim;

namespace {

const char* kDemoScript = R"(# built-in demo: connect, play with the controls, hold the mixer key
at 0.2 link up
at 8 track bass
at 8.5 knob bass p1 200
at 9 knob bass filter 90
at 10 play
at 11 page 1
at 12 hold mixer on
at 13 mixer kick 120
at 14 hold mixer off
at 15 track fx1
at 15.5 knob fx1 p1 180
at 17 track lead
at 17.5 hold project on
at 18.5 hold project off
at 19 hold tempo on
at 20 hold tempo off
at 21 holdstep 3
at 22 holdstep none
at 23 rec on
at 24 track kick
at 25 rec off
at 26 stop
)";

struct Args {
  opz_desktop::SessionConfig session;
  double scale = 2.0 / 3;  // window points per framebuffer pixel; 2/3 = a third of the former 2x window
  double speed = 1.0;
  std::string scenario, out;
  int headlessFrames = 0, every = 30;
  bool usb = false;
  int usbCheckSeconds = 0;
};

void usage() {
  fprintf(stderr,
          "usage: opz_sim [--size WxH] [--scale X] [--mtu N] [--mode ble|plain] [--seed N] [--faults P] [--speed X]\n"
          "               [--bank recorded] [--scenario FILE] [--headless-frames N --out DIR [--every K]]\n"
          "       opz_sim --usb [--size WxH] [--scale X] (macOS)\n"
          "       opz_sim --usb-check SECONDS (macOS)\n");
}

bool parseArgs(int argc, char** argv, Args& a) {
  auto& cfg = a.session;
  auto& rig = cfg.rig;
  bool virtualOptions = false;
  for (int i = 1; i < argc;) {
    const std::string k = argv[i++];
    if (k == "--usb") { a.usb = true; continue; }
    if (i == argc) return false;
    const char* v = argv[i++];
    if (k != "--usb-check" && k != "--size" && k != "--scale") virtualOptions = true;
    if (k == "--size") {
      if (!opz_desktop::parseSize(v, cfg.width, cfg.height)) return false;
    } else if (k == "--scale") {
      char* end;
      const double scale = std::strtod(v, &end);
      if (end == v || *end || !(scale >= 0.25 && scale <= 16)) return false;
      a.scale = scale;
    } else if (k == "--usb-check") {
      char* end;
      const long seconds = std::strtol(v, &end, 10);
      if (end == v || *end || seconds < 1 || seconds > 600) return false;
      a.usb = true;
      a.usbCheckSeconds = static_cast<int>(seconds);
    } else if (k == "--mtu") {
      char* end;
      const long mtu = std::strtol(v, &end, 10);
      if (end == v || *end || mtu < 0 || mtu > 517) return false;
      rig.link.mtu = static_cast<size_t>(mtu);
    }
    else if (k == "--mode") rig.link.mode = std::string(v) == "plain" ? LinkMode::Plain : LinkMode::Ble;
    else if (k == "--seed") rig.setSeed((uint64_t)atoll(v));
    else if (k == "--faults") rig.link.down = rig.link.up = FaultSpec::uniform(std::max(0.0, atof(v)));
    else if (k == "--speed") a.speed = atof(v);
    else if (k == "--bank" && std::string(v) == "recorded") {
      Scenario recorded;
      recorded.config.push_back({"bank", {"recorded"}});
      recorded.applyTo(rig);
    } else if (k == "--scenario") a.scenario = v;
    else if (k == "--out") a.out = v;
    else if (k == "--headless-frames") a.headlessFrames = atoi(v);
    else if (k == "--every") a.every = std::max(1, atoi(v));
    else return false;
  }
  return !(a.usb && virtualOptions) && std::isfinite(a.speed) && a.speed > 0;
}

double wallSeconds() {
  using namespace std::chrono;
  static const auto t0 = steady_clock::now();
  return duration<double>(steady_clock::now() - t0).count();
}

int runScenario(opz_desktop::Session& s, const Scenario& sc) {
  const auto r = s.runScenario(sc);
  const char* status = !r.ok ? "FAILED" : r.stopped ? "stopped early" : "OK";
  printf("scenario '%s': %d commands, %d expectations, %s\n", sc.name.c_str(), r.commands, r.expects, status);
  for (auto& f : r.failures) printf("  FAIL %s\n", f.c_str());
  for (int id : r.hostIds) {
    if (opz::outgoingAllowed(static_cast<uint8_t>(id))) continue;
    printf("  FAIL host sent id %02x\n", static_cast<unsigned>(id));
    return 1;
  }
  return r.ok ? 0 : 1;
}

int headless(const Args& a, opz_desktop::Session& s, const Scenario& sc) {
  std::error_code ec;
  std::filesystem::create_directories(a.out, ec);
  if (ec) { fprintf(stderr, "%s: %s\n", a.out.c_str(), ec.message().c_str()); return 1; }
  int rc = 0, dumped = 0;
  auto dump = [&](const std::string& name) {
    const auto fb = s.framebuffer();
    std::string path = a.out + "/" + name;
    if (opz_desktop::writePng565(path.c_str(), fb.px, fb.width, fb.height)) return true;
    fprintf(stderr, "cannot write %s\n", path.c_str());
    return false;
  };
  s.observer = [&](double) {
    if (s.frames() % a.every == 0) {
      char name[64];
      snprintf(name, sizeof name, "frame_%05u.png", s.frames());
      if (dump(name)) dumped++;
      else rc = 1;
    }
    if (s.frames() >= (unsigned)a.headlessFrames) throw ScenarioRunner::Stop();
  };
  try {
    rc |= runScenario(s, sc);
    // Keep the frame cadence after the last command, up to the requested frame.
    while (s.frames() < (unsigned)a.headlessFrames) s.step(s.now() + 1.0 / 30);
  } catch (const ScenarioRunner::Stop&) {}
  s.observer = {};
  s.renderNow();
  if (!dump("final.png")) rc = 1;
  printf("headless: %u frames, %d PNGs + final.png in %s; phase %s, bank %s, renders %u\n", s.frames(), dumped, a.out.c_str(),
         opz::phaseName(s.state().phase), s.rig().bankMatches() ? "matches the unit" : "differs", s.renders());
  return rc;
}

struct StopRun {};

struct Keys {
  opz_desktop::Session& s;
  int encoderFocus = 0;
  bool linkDown = false, faulty = false;
  int muteMode[16] = {};
  Rng rng{99};
  int heldStep = -1;

  VirtualOpz& d() { return s.dev(); }

  void turn(int enc, int dir, bool fine) {
    int t = d().track();
    ui::ParamView pv[4];
    ui::mapParams(t, d().page(), s.state().sound[t], true, pv);
    int idx = pv[enc & 3].index;
    int cur = d().bank()[(size_t)d().pattern() * layout::kPatternSize + layout::kSoundAt + (size_t)t * 18 + idx];
    d().turnKnob(t, idx, cur + dir * (fine ? 1 : 8));
  }

  void key(SDL_Scancode sc, bool down, bool repeat, Uint16 mod) {
    static const SDL_Scancode trackKeys[] = {
        SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6,
        SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0, SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS,
        SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R};
    static const std::pair<SDL_Scancode, PanelKey> buttons[] = {
        {SDL_SCANCODE_M, PanelKey::Mixer}, {SDL_SCANCODE_P, PanelKey::Project}, {SDL_SCANCODE_T, PanelKey::Tempo},
        {SDL_SCANCODE_K, PanelKey::Track}, {SDL_SCANCODE_J, PanelKey::Screen}};
    if (!repeat) {
      if (sc == SDL_SCANCODE_LSHIFT) return d().shift(down);
      for (auto [code, button] : buttons) if (sc == code) return d().holdKey(button, down);
      for (int i = 0; i < 16; ++i) {
        if (sc != trackKeys[i]) continue;
        if (down && !(mod & KMOD_ALT)) return d().selectTrack(i);
        if (down || i == heldStep) {
          heldStep = down ? i : -1;
          d().holdStep(heldStep);
        }
        return;
      }
    }
    if (!down) return;
    bool fine = mod & KMOD_CTRL;
    switch (sc) {
      case SDL_SCANCODE_LEFT: if (encoderFocus > 0) encoderFocus--; printf("encoder %d\n", encoderFocus + 1); break;
      case SDL_SCANCODE_RIGHT: if (encoderFocus < 3) encoderFocus++; printf("encoder %d\n", encoderFocus + 1); break;
      case SDL_SCANCODE_UP: turn(encoderFocus, +1, fine); break;
      case SDL_SCANCODE_DOWN: turn(encoderFocus, -1, fine); break;
      case SDL_SCANCODE_A: turn(0, +1, fine); break;
      case SDL_SCANCODE_Z: turn(0, -1, fine); break;
      case SDL_SCANCODE_S: turn(1, +1, fine); break;
      case SDL_SCANCODE_X: turn(1, -1, fine); break;
      case SDL_SCANCODE_D: turn(2, +1, fine); break;
      case SDL_SCANCODE_C: turn(2, -1, fine); break;
      case SDL_SCANCODE_F: turn(3, +1, fine); break;
      case SDL_SCANCODE_V: turn(3, -1, fine); break;
      default: break;
    }
    if (repeat) return;
    switch (sc) {
      case SDL_SCANCODE_TAB: d().setPage((d().page() + 1) & 3); break;
      case SDL_SCANCODE_SPACE: if (d().playing()) d().stop(); else d().play(); break;
      case SDL_SCANCODE_BACKSPACE: d().record(!d().recording()); break;
      case SDL_SCANCODE_B:
        linkDown = !linkDown;
        if (linkDown) s.rig().link().linkDown(s.now()); else s.rig().link().linkUp(s.now());
        printf("link %s\n", linkDown ? "down" : "up");
        break;
      case SDL_SCANCODE_G: { int t = d().track(); muteMode[t] = (muteMode[t] + 1) % 3; d().mute(t, muteMode[t]); break; }
      case SDL_SCANCODE_N: d().sendNote(d().track(), 48 + (int)rng.below(24), 100, 0.3); break;
      case SDL_SCANCODE_LEFTBRACKET: d().selectPattern((d().pattern() + 15) & 15); break;
      case SDL_SCANCODE_RIGHTBRACKET: d().selectPattern((d().pattern() + 1) & 15); break;
      case SDL_SCANCODE_SEMICOLON: d().switchProject((d().project() + 9) % 10); break;
      case SDL_SCANCODE_APOSTROPHE: d().switchProject((d().project() + 1) % 10); break;
      case SDL_SCANCODE_F2: d().setTempo(d().tempo() - 5); break;
      case SDL_SCANCODE_F3: d().setTempo(d().tempo() + 5); break;
      case SDL_SCANCODE_F5:
        faulty = !faulty;
        s.rig().link().config().down = s.rig().link().config().up = faulty ? FaultSpec::uniform(0.01) : FaultSpec();
        printf("packet faults %s\n", faulty ? "1%" : "off");
        break;
      case SDL_SCANCODE_F6: d().replacePattern(d().pattern()); break;
      case SDL_SCANCODE_F7: d().loseEdit(); break;
      case SDL_SCANCODE_F8: d().setMixerLevel(d().track(), (int)rng.below(256)); break;
      default: break;
    }
  }
};

struct Window {
  SDL_Window* win = nullptr;
  SDL_Renderer* ren = nullptr;
  SDL_Texture* tex = nullptr;
  int w = 0;
  bool open(const Args& a, const char* title = "OP-Z Companion simulator") {
    w = a.session.width;
    const int h = a.session.height;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return false; }
    win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (int)std::lround(w * a.scale),
                           (int)std::lround(h * a.scale), SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return false; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError()); return false; }
    int dw = 0, dh = 0;
    SDL_GetRendererOutputSize(ren, &dw, &dh);  // backing pixels: nearest only when each pixel maps to a whole block
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, dw % w == 0 && dh % h == 0 ? "nearest" : "linear");
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w, h);
    return tex != nullptr;
  }
  void present(const uint16_t* px) {
    SDL_UpdateTexture(tex, nullptr, px, w * 2);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, nullptr, nullptr);
    SDL_RenderPresent(ren);
  }
  ~Window() {
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
  }
};

#ifdef __APPLE__
int runUsb(const Args& a) {
  const bool checking = a.usbCheckSeconds > 0;
  Window win;
  if (!checking && !win.open(a, "OP-Z Companion | USB MIDI")) return 2;
  opz_desktop::UsbMidi usb;
  if (!usb.open()) return 2;

  const int width = a.session.width, height = a.session.height;
  std::vector<uint16_t> pixels(static_cast<size_t>(width) * height);
  ui::Ui ui({pixels.data(), width, height});
  const double start = wallSeconds();
  auto lastPhase = usb.state().phase;
  puts("Waiting for OP-Z over USB MIDI.");
  for (;;) {
    const double now = wallSeconds() - start;
    bool exposed = false;
    if (checking) {
      CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true);
    } else {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) return 0;
        if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_EXPOSED) exposed = true;
      }
    }

    usb.step(now);
    const auto& state = usb.state();
    const bool redraw = ui.update(state, now);
    if ((redraw || exposed) && !checking) win.present(pixels.data());
    if (state.phase != lastPhase) {
      printf("USB StateSync: %s\n", opz::phaseName(state.phase));
      lastPhase = state.phase;
    }
    if (checking && now >= a.usbCheckSeconds) {
      const auto& stats = state.stats;
      const auto& model = ui.model();
      printf("USB StateSync: frames in=%u out=%u, malformed=%u, parts=%u, banks=%u, "
             "bank transfer=%.2fs, edits=%u, CCs=%u\n",
             stats.framesIn, stats.framesOut, stats.malformedFrames, stats.partsReceived, stats.banksReceived,
             stats.lastBankSeconds, stats.editsApplied, stats.paramCcs);
      printf("UI: %s, track=%d (0-based), page=%d (0-based), playing=%d\n",
             ui.screenName(), model.track, model.page, model.playing);
      return state.phase == opz::ConnectionPhase::Connected && state.bankValid ? 0 : 1;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }
}
#endif

int interactive(const Args& a, opz_desktop::Session& s, const Scenario* sc) {
  Window win;
  if (!win.open(a)) return 2;
  Keys keys{s};
  bool quit = false;
  double lastTitle = 0;
  auto pump = [&](double now) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) quit = true;
      else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        const auto scancode = e.key.keysym.scancode;
        if (scancode == SDL_SCANCODE_ESCAPE) quit = true;
        else keys.key(scancode, e.type == SDL_KEYDOWN, e.key.repeat != 0, e.key.keysym.mod);
      }
    }
    win.present(s.pixels().data());
    if (now - lastTitle > 0.5) {
      lastTitle = now;
      char t[160];
      snprintf(t, sizeof t, "OP-Z Companion sim | t=%.1fs | %s | track %d | pattern %d%s", now, opz::phaseName(s.state().phase), s.dev().track() + 1,
               s.dev().pattern() + 1, s.dev().playing() ? " | playing" : "");
      SDL_SetWindowTitle(win.win, t);
    }
    if (quit) throw StopRun();
  };
  double start = wallSeconds();
  int rc = 0;
  try {
    if (sc) {
      s.observer = [&](double now) {
        pump(now);
        double ahead = now / a.speed - (wallSeconds() - start);
        if (ahead > 0) std::this_thread::sleep_for(std::chrono::duration<double>(ahead));
      };
      rc = runScenario(s, *sc);
      s.observer = {};  // the keyboard still drives the unit after the script
    } else s.rig().link().linkUp(0.3);
    while (true) {
      pump(s.now());
      s.step(std::max(s.now(), (wallSeconds() - start) * a.speed));
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  } catch (const StopRun&) {}
  s.observer = {};
  return rc;
}
}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  Args a;
  if (!parseArgs(argc, argv, a)) { usage(); return 2; }
  if (a.usb) {
#ifdef __APPLE__
    return runUsb(a);
#else
    fprintf(stderr, "USB MIDI mode requires macOS.\n");
    return 2;
#endif
  }
  Scenario scn;
  std::string err;
  if (!a.scenario.empty()) {
    if (!Scenario::load(a.scenario, scn, err)) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
    scn.applyTo(a.session.rig);
  } else if (a.headlessFrames > 0) {
    if (!Scenario::parse(kDemoScript, scn, err)) { fprintf(stderr, "demo script: %s\n", err.c_str()); return 2; }
    scn.name = "built-in demo";
  }
  opz_desktop::Session session(a.session);
  if (a.headlessFrames > 0) {
    if (a.out.empty()) { fprintf(stderr, "--headless-frames needs --out DIR\n"); return 2; }
    return headless(a, session, scn);
  }
  printf("OP-Z Companion simulator: the keyboard drives the virtual OP-Z. See the header of platform/desktop/sim/main.cpp for keys.\n");
  return interactive(a, session, a.scenario.empty() ? nullptr : &scn);
}
