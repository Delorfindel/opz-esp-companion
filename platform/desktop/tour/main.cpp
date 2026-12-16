// SPDX-License-Identifier: MIT
// opz_tour OUTDIR [WxH ...]: drives the in-process virtual OP-Z through a fixed tour of instrument actions and
// writes one PNG per stop. Every pixel comes from real protocol bytes: VirtualOpz -> BLE-MIDI packets (MTU 185)
// -> BleMidiDecoder -> Companion -> ui::Ui. Deterministic (virtual clock, fixed seed).
#include <cstdio>
#include <string>

#include "png_writer.h"
#include "session.h"

using opz::sim::PanelKey;
using Phase = opz::ConnectionPhase;

namespace {

struct Stop {
  const char* name;
  void (*act)(opz::sim::VirtualOpz&);
  double settle;  // seconds of virtual time after the action
};

int run(const std::string& dir, int w, int h) {
  opz_desktop::SessionConfig cfg;
  cfg.width = w;
  cfg.height = h;
  cfg.rig.setSeed(7);
  cfg.rig.link.mtu = 185;
  opz_desktop::Session s(cfg);
  int failures = 0;
  auto snap = [&](const char* name, Phase expected) {
    if (s.state().phase != expected) {
      std::fprintf(stderr, "%s: expected %s, got %s\n", name, opz::phaseName(expected),
                   opz::phaseName(s.state().phase));
      ++failures;
      return;
    }
    s.renderNow();
    std::string path = dir + "/" + name + ".png";
    if (!opz_desktop::writePng565(path.c_str(), s.pixels().data(), w, h)) {
      std::fprintf(stderr, "cannot write %s\n", path.c_str());
      ++failures;
    }
    std::printf("%-28s phase=%-13s track=%2d page=%d playing=%d\n", name, opz::phaseName(s.state().phase),
                s.state().panel.track, s.state().panel.page, s.state().playhead.playing());
  };
  double t = 0;
  auto at = [&](double dt) { t += dt; s.step(t); };

  // Link comes up: the opening burst and bank transfer.
  s.rig().link().searching(t);
  at(0.15);
  snap("00a_searching", Phase::Searching);
  s.rig().link().linkUp(t);
  at(0.15);
  snap("00b_connecting", Phase::Connecting);
  at(0.7);
  snap("01_synchronizing", Phase::Synchronizing);
  at(15);  // bank transfer and settle
  const Stop stops[] = {
      {"02_instrument_kick", [](auto& d) { d.selectTrack(0); d.setPage(0); }, 0.5},
      {"03_instrument_bass", [](auto& d) { d.selectTrack(4); }, 0.5},
      {"04_knob_turn", [](auto& d) { d.turnKnob(4, 8, 230); }, 0.2},
      {"05_page_envelope", [](auto& d) { d.setPage(1); }, 0.5},
      {"06_page_lfo", [](auto& d) { d.setPage(2); }, 0.5},
      {"07_page_send", [](auto& d) { d.setPage(3); }, 0.5},
      {"08_lead_playing", [](auto& d) { d.setPage(0); d.selectTrack(5); d.play(); }, 1.3},
      {"09_arp_playing", [](auto& d) { d.selectTrack(6); }, 0.9},
      {"10_recording", [](auto& d) { d.record(true); }, 0.4},
      {"11_tracks_key", [](auto& d) { d.record(false); d.holdKey(PanelKey::Screen, true); }, 0.4},
      {"12_mixer_key", [](auto& d) { d.holdKey(PanelKey::Screen, false); d.setMixerLevel(1, 90); d.mute(2, 2); d.holdKey(PanelKey::Mixer, true); }, 1.0},
      {"13_project_key", [](auto& d) { d.holdKey(PanelKey::Mixer, false); d.holdKey(PanelKey::Project, true); }, 1.0},
      {"14_tempo_key", [](auto& d) { d.holdKey(PanelKey::Project, false); d.holdKey(PanelKey::Tempo, true); }, 1.0},
      {"15_held_step", [](auto& d) { d.holdKey(PanelKey::Tempo, false); d.selectTrack(0); d.holdStep(4); }, 1.0},
      {"16_fx1", [](auto& d) { d.holdStep(-1); d.selectTrack(8); }, 1.0},
      {"17_tape", [](auto& d) { d.selectTrack(10); }, 0.6},
      {"18_master", [](auto& d) { d.selectTrack(11); }, 0.6},
      {"19_perform", [](auto& d) { d.selectTrack(12); }, 0.6},
      {"20_module", [](auto& d) { d.selectTrack(13); }, 0.6},
      {"21_lights", [](auto& d) { d.selectTrack(14); }, 0.6},
      {"22_motion", [](auto& d) { d.selectTrack(15); }, 0.6},
  };
  for (const Stop& st : stops) {
    st.act(s.dev());
    at(st.settle);
    snap(st.name, Phase::Connected);
  }
  s.dev().stop();
  s.rig().link().linkDown(t);
  at(1.0);
  snap("23_link_lost", Phase::Reconnecting);
  // Let the old replica session expire so the next hello gets a fresh panel snapshot.
  at(6.0);
  s.rig().link().linkUp(t);
  at(0.9);
  snap("24_resync", Phase::Synchronizing);
  at(15);
  s.dev().setPage(0);
  at(0.4);
  snap("25_reconnected", Phase::Connected);
  return failures;
}

}  // namespace

int main(int argc, char** argv) { return opz_desktop::runCaptures(argc, argv, run); }
