// SPDX-License-Identifier: MIT
#include "virtual/scenario.h"
#include "virtual/fixture_bank.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <climits>
#include <iterator>
#include <tuple>
#include <fstream>
#include <sstream>

namespace opz::sim {

namespace {
std::string lower(std::string s) {
  for (auto& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

bool toInt(const std::string& s, int& v) {
  char* end = nullptr;
  long x = std::strtol(s.c_str(), &end, 0);
  if (s.empty() || *end || x < INT_MIN || x > INT_MAX) return false;
  v = (int)x;
  return true;
}
bool toDouble(const std::string& s, double& v) {
  char* end = nullptr;
  double x = std::strtod(s.c_str(), &end);
  if (s.empty() || *end || !std::isfinite(x)) return false;
  v = x;
  return true;
}
int namedIndex(const std::string& s, int count, const char* (*name)(size_t)) {
  int v;
  if (toInt(s, v)) return v >= 0 && v < count ? v : -1;
  const auto key = lower(s);
  for (int i = 0; i < count; ++i) if (key == name(i)) return i;
  return -1;
}

// Arguments are read by position so optional values and C++ argument evaluation order are independent.
// The runner catches errors per line and reports them alongside failed expectations.
struct BadArgument { std::string message; };
struct Args {
  const std::vector<std::string>& words;
  const std::string& at(size_t i) const {
    if (i >= words.size()) throw BadArgument{"missing argument " + std::to_string(i)};
    return words[i];
  }
  int number(size_t i) const {
    int v;
    if (!toInt(at(i), v)) throw BadArgument{"invalid integer " + at(i)};
    return v;
  }
  int number(size_t i, int fallback) const { return i < words.size() ? number(i) : fallback; }
  double real(size_t i) const {
    double v;
    if (!toDouble(at(i), v)) throw BadArgument{"invalid number " + at(i)};
    return v;
  }
  bool flag(size_t i) const {
    const auto s = lower(at(i));
    if (s == "on" || s == "yes" || s == "true" || s == "down" || s == "1") return true;
    if (s == "off" || s == "no" || s == "false" || s == "up" || s == "0") return false;
    throw BadArgument{"expected on/off, got " + s};
  }
  int track(size_t i = 1) const {
    int t = parseTrack(at(i));
    if (t < 0) throw BadArgument{"unknown track " + at(i)};
    return t;
  }
  int param(size_t i = 2) const {
    int p = parseParam(at(i));
    if (p < 0) throw BadArgument{"unknown parameter " + at(i)};
    return p;
  }
  int heldStep() const { return lower(at(1)) == "none" ? -1 : number(1); }
  int mute() const {
    const auto mode = lower(at(2));
    if (mode == "off") return 0;
    if (mode == "audio") return 1;
    if (mode == "mute") return 2;
    throw BadArgument{"unknown mute mode " + mode};
  }
  Bytes hex(size_t from) const {
    Bytes out;
    for (size_t i = from; i < words.size(); ++i) {
      auto token = words[i];
      auto star = token.find('*');
      int repeats = 1;
      if (star != std::string::npos) {
        if (!toInt(token.substr(star + 1), repeats) || repeats < 0) throw BadArgument{"invalid repeat " + token};
        token.erase(star);
      }
      Bytes bytes;
      if (token.empty() || !parseHex(token, bytes)) throw BadArgument{"invalid hex " + token};
      for (int n = 0; n < repeats; ++n) out.insert(out.end(), bytes.begin(), bytes.end());
    }
    return out;
  }
};

struct Key { const char* name; PanelKey id; bool PanelState::*held; };
Key panelKey(const std::string& name) {
  static const Key keys[] = {{"mixer", PanelKey::Mixer, &PanelState::mixerKey},
                              {"project", PanelKey::Project, &PanelState::projectKey},
                              {"tempo", PanelKey::Tempo, &PanelState::tempoKey},
                              {"track", PanelKey::Track, &PanelState::trackKey},
                              {"screen", PanelKey::Screen, &PanelState::screenKey}};
  const auto k = lower(name);
  for (auto key : keys) if (key.name == k) return key;
  throw BadArgument{"unknown key " + name};
}
}  // namespace

int parseTrack(const std::string& s) { return namedIndex(s, kTracks, trackName); }
int parseParam(const std::string& s) { return namedIndex(s, kSoundParams, soundParamName); }

bool Scenario::parse(const std::string& text, Scenario& out, std::string& err) {
  out = Scenario();
  std::istringstream in(text);
  std::string line;
  int no = 0;
  while (std::getline(in, line)) {
    ++no;
    auto fail = [&](std::string why) {
      err = "line " + std::to_string(no) + ": " + why;
      return false;
    };
    auto hash = line.find('#');
    if (hash != std::string::npos) {
      auto comment = line.substr(hash + 1);
      comment.erase(0, comment.find_first_not_of(" \t"));
      auto metadata = [&](const std::string& key, std::string& field) {
        if (comment.rfind(key, 0) != 0) return;
        field = comment.substr(key.size());
        field.erase(0, field.find_first_not_of(" \t"));
      };
      metadata("name:", out.name);
      metadata("description:", out.description);
      line.erase(hash);
    }
    std::istringstream ws(line);
    std::string word;
    if (!(ws >> word)) continue;
    const auto verb = lower(word);
    using Words = std::istream_iterator<std::string>;
    if (verb == "config") {
      if (!out.lines.empty() || !(ws >> word)) return fail("config must come first and have a key");
      out.config.push_back({lower(word), {Words(ws), Words()}});
      continue;
    }
    ScnLine l;
    l.lineNo = no;
    if (verb == "at") {
      if (!(ws >> word) || !toDouble(word, l.at) || l.at < 0 || !(ws >> word)) return fail("bad `at`");
      l.pinned = lower(word) == "expect";
    } else if (verb != "expect") return fail("unknown directive '" + word + "'");
    l.expect = l.pinned || verb == "expect";
    if (l.expect && !(ws >> word)) return fail("empty expect");
    l.args.push_back(lower(word));
    l.args.insert(l.args.end(), Words(ws), Words());
    out.lines.push_back(std::move(l));
  }
  return true;
}

bool Scenario::load(const std::string& path, Scenario& out, std::string& err) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { err = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parse(ss.str(), out, err)) { err = path + ": " + err; return false; }
  if (out.name.empty()) out.name = path.substr(path.find_last_of('/') + 1);
  return true;
}

bool Scenario::fixedTransport() const {
  for (auto& c : config)
    if (c.first == "fixed") return true;
  return false;
}

double Scenario::tail() const {
  for (auto& c : config)
    if (c.first == "tail" && !c.second.empty()) { double v; if (toDouble(c.second[0], v)) return v; }
  return 2.0;
}

void Scenario::applyTo(RigConfig& rc) const {
  for (const auto& [k, a] : config) {
    double d = 0;
    int i = 0;
    if (k == "randommtu") rc.link.randomMtu = true;
    else if (k == "bumptransfer") rc.device.bumpTransferOnRestart = true;
    else if (a.empty()) continue;
    else if (k == "mtu" && toInt(a[0], i) && i >= 0 && i <= 517) rc.link.mtu = i;
    else if (k == "mode") rc.link.mode = lower(a[0]) == "plain" ? LinkMode::Plain : LinkMode::Ble;
    else if (k == "seed" && toInt(a[0], i)) rc.setSeed((uint64_t)i);
    else if (k == "tempo" && toInt(a[0], i)) rc.device.tempo = i;
    else if (k == "latency" && toDouble(a[0], d)) rc.link.latency = d;
    else if (k == "jitter" && toDouble(a[0], d)) rc.link.jitter = d;
    else if (k == "project" && toInt(a[0], i)) rc.device.project = i;
    else if (k == "pattern" && toInt(a[0], i)) rc.device.pattern = i;
    else if (k == "transfer" && toInt(a[0], i)) rc.device.transferId = (uint16_t)i;
    else if (k == "compression") {
      const auto mode = lower(a[0]);
      rc.device.compression = mode == "stored" ? Compression::Stored : mode == "mixed" ? Compression::Mixed : Compression::Fixed;
    } else if (k == "bank" && lower(a[0]) == "recorded") {
#ifdef OPZ_FIXTURES_DIR
      rc.device.bankFixture = std::string(OPZ_FIXTURES_DIR) + "/demo-session.hex";
#endif
    } else if (k == "plainchunk" && toInt(a[0], i) && i >= 0) rc.link.plainChunk = (size_t)i;
  }
}

ScnResult ScenarioRunner::run(const Scenario& s) {
  ScnResult r;
  double lastAt = 0;
  for (const auto& l : s.lines) lastAt = std::max(lastAt, l.at);
  const double endT = lastAt + s.tail();
  // Bare expects run just before the next timed line. Break ties in file order.
  std::vector<std::tuple<double, bool, size_t>> events;
  double next = endT;
  for (size_t i = s.lines.size(); i-- > 0;) {
    const auto& l = s.lines[i];
    const bool timed = !l.expect || l.pinned;
    if (timed) next = l.at;
    events.emplace_back(next, timed, i);
  }
  std::sort(events.begin(), events.end());
  try {
    for (auto [time, timed, i] : events) {
      const auto& l = s.lines[i];
      rig_.advanceTo(time);
      std::string err;
      if (l.expect) ++r.expects;
      else ++r.commands;
      try {
        if (l.expect ? check(l, err) : command(l, err)) continue;
      } catch (const BadArgument& e) {
        err = e.message;
      }
      r.ok = false;
      std::ostringstream msg;
      msg << s.name << ':' << l.lineNo << ": " << (l.expect ? "expect " : "");
      for (const auto& arg : l.args) msg << arg << ' ';
      msg << "failed at t=" << rig_.now() << ": " << err;
      r.failures.push_back(msg.str());
    }
    rig_.advanceTo(endT);
  } catch (const Stop&) {
    r.stopped = true;
  }
  r.endTime = rig_.now();
  for (auto& f : rig_.link().hostFrames())
    if (f.size() > 5) r.hostIds.insert(f[5]);
  return r;
}

bool ScenarioRunner::command(const ScnLine& l, std::string& err) {
  const Args a{l.args};
  const auto& v = a.at(0);
  auto& d = rig_.dev();
  auto& lk = rig_.link();
  auto& link = lk.config();
  if (v == "link") {
    const auto w = lower(a.at(1));
    if (w == "up") lk.linkUp(rig_.now());
    else if (w == "down") lk.linkDown(rig_.now());
    else if (w == "searching") lk.searching(rig_.now());
    else throw BadArgument{"link up|down|searching"};
  } else if (v == "track") d.selectTrack(a.track(), a.number(2, 0));
  else if (v == "page") d.setPage(a.number(1));
  else if (v == "play") d.play();
  else if (v == "stop") d.stop();
  else if (v == "hold") d.holdKey(panelKey(a.at(1)).id, a.flag(2));
  else if (v == "shift") d.shift(a.flag(1));
  else if (v == "holdstep") d.holdStep(a.heldStep());
  else if (v == "rec") d.record(a.flag(1));
  else if (v == "knob") d.turnKnob(a.track(), a.param(), a.number(3));
  else if (v == "mixer") d.setMixerLevel(a.track(), a.number(2));
  else if (v == "mute") d.mute(a.track(), a.mute());
  else if (v == "step") d.setStepNote(a.track(), a.number(2), a.number(5, 0), a.number(3), a.number(4, 100));
  else if (v == "clearstep") d.clearStep(a.track(), a.number(2));
  else if (v == "replace") d.replacePattern(a.number(1));
  else if (v == "pattern") d.selectPattern(a.number(1));
  else if (v == "project") d.switchProject(a.number(1));
  else if (v == "tempo") d.setTempo(a.number(1));
  else if (v == "note") d.sendNote(a.track(), a.number(2), a.number(3, 100), l.args.size() > 4 ? a.real(4) : 0.2);
  else if (v == "loseedit") d.loseEdit();
  else if (v == "edits") {
    if (lower(a.at(1)) == "begin") d.beginEdits();
    else if (lower(a.at(1)) == "end") d.endEdits();
    else throw BadArgument{"edits begin|end"};
  } else if (v == "burst") {
    if (lower(a.at(1)) != "knob") throw BadArgument{"expected burst knob"};
    const int t = a.track(2), p = a.param(3), n = a.number(6);
    const int64_t from = a.number(4), to = a.number(5);
    const double interval = l.args.size() > 7 ? a.real(7) : 0, start = rig_.now();
    for (int i = 0; i < n; i++) {
      if (interval > 0 && i) rig_.advanceTo(start + i * interval);
      d.turnKnob(t, p, n > 1 ? from + (to - from) * i / (n - 1) : to);
    }
  } else if (v == "fault") {
    const auto dir = lower(a.at(1));
    FaultSpec f;
    if (dir == "all") f = FaultSpec::uniform(a.real(2));
    else if (dir != "off") {
      if (dir != "down" && dir != "up" && dir != "both") throw BadArgument{"unknown direction " + dir};
      for (size_t i = 2; i < l.args.size(); i += 2) {
        const auto key = lower(a.at(i));
        double value = a.real(i + 1);
        if (key == "drop") f.drop = value;
        else if (key == "corrupt") f.corrupt = value;
        else if (key == "dup") f.dup = value;
        else if (key == "delay") f.delay = value;
        else if (key == "delaymax") f.delayMax = value;
        else throw BadArgument{"unknown fault " + key};
      }
    }
    if (dir != "up") link.down = f;
    if (dir != "down") link.up = f;
  } else if (v == "mtu") {
    const int mtu = a.number(1);
    if (mtu < 0 || mtu > 517) throw BadArgument{"MTU outside 0..517"};
    link.mtu = mtu;
  } else if (v == "mode") link.mode = lower(a.at(1)) == "plain" ? LinkMode::Plain : LinkMode::Ble;
  else if (v == "raw") d.sendRaw(a.hex(1));
  else if (v == "frame") d.sendFrame(a.number(1), a.hex(2));
  else if (v == "rawble") lk.injectToHost(a.hex(1), rig_.now() + link.latency);
  else if (v == "ackstall") d.config().ackStall = a.flag(1);
  else if (v == "corruptbank") d.config().corruptNextBank = a.number(1, 1);
  else if (v == "deaf") d.config().deafToHello = a.flag(1);
  else if (v == "mark") {
    for (int i = 0; i < 16; i++) marked_[i] = rig_.state().playhead.trackStep(i);
  } else {
    err = "unknown command " + v;
    return false;
  }
  return true;
}

namespace {
bool cmp(double a, const std::string& op, double b) {
  if (op == "==" || op == "=") return a == b;
  if (op == ">=") return a >= b;
  if (op == "<=") return a <= b;
  if (op == ">") return a > b;
  if (op == "<") return a < b;
  if (op == "!=") return a != b;
  return false;
}
}  // namespace

bool ScenarioRunner::check(const ScnLine& l, std::string& err) {
  const Args a{l.args};
  const auto& w = a.at(0);
  const auto& s = rig_.state();
  const auto& d = rig_.dev();
  auto eq = [&](long got, long want) {
    if (got == want) return true;
    err = "got " + std::to_string(got) + ", wanted " + std::to_string(want);
    return false;
  };
  if (w == "phase") {
    if (phaseName(s.phase) == lower(a.at(1))) return true;
    err = std::string("phase is ") + phaseName(s.phase);
    return false;
  }
  if (w == "track") return eq(s.panel.track, a.number(1));
  if (w == "playing") return eq(s.panel.playing, a.flag(1));
  if (w == "page") return eq(s.panel.page, a.number(1));
  if (w == "octave") return eq(s.panel.octave, a.number(1));
  if (w == "heldstep") return eq(s.panel.heldStep, a.heldStep());
  if (w == "shift") return eq(s.panel.shift, a.flag(1));
  if (w == "rec") return eq(s.panel.recording, a.flag(1));
  if (w == "key") {
    const auto key = lower(a.at(1));
    if (key == "shift") return eq(s.panel.shift, a.flag(2));
    if (key == "rec") return eq(s.panel.recording, a.flag(2));
    return eq(s.panel.*panelKey(key).held, a.flag(2));
  }
  if (w == "level") return eq(s.panel.levels[a.track()], a.number(2));
  if (w == "sound") return eq(s.sound[a.track()][a.param()], a.number(3));
  if (w == "pattern") return eq(s.playAddress.pattern(), a.number(1));
  if (w == "project") return eq(s.playAddress.project(), a.number(1));
  if (w == "bankaddress") return eq(s.bankAddress.raw, a.number(1));
  if (w == "tempo") return eq(s.global.tempo(), a.number(1));
  if (w == "bankvalid") return eq(s.bankValid, a.flag(1));
  if (w == "live") return eq(s.sessionLive, a.flag(1));
  if (w == "bank") {
    if (a.at(1) != "match" && a.at(1) != "differs") throw BadArgument{"bank match|differs"};
    return eq(rig_.bankMatches(), a.at(1) == "match");
  }
  if (w == "banksound" || w == "mute" || w == "step") {
    if (!s.bankValid) { err = "no bank"; return false; }
    const int pat = (s.hasPlayAddress ? s.playAddress : s.bankAddress).pattern(), t = a.track();
    if (w == "banksound") {
      uint8_t snd[kSoundParams];
      s.bank.sound(pat, t, snd);
      return eq(snd[a.param()], a.number(3));
    }
    if (w == "mute") return eq(s.bank.muted(pat, t) ? 2 : s.bank.audioMuted(pat, t) ? 1 : 0, a.mute());
    NoteSlot slots[8];
    const size_t count = s.bank.notes(pat, t, a.number(2), slots, 8);
    const int want = a.number(4);
    if (a.at(3) == "notes") return eq(count, want);
    if (a.at(3) != "note") throw BadArgument{"step TRACK STEP notes|note N"};
    for (size_t i = 0; i < count; ++i) if (slots[i].note == want) return true;
    err = "note not on step";
    return false;
  }
  if (w == "midi") {
    if (a.at(1) == "valid") return eq(s.midi.valid, l.args.size() == 2 || a.flag(2));
    if (a.at(1) != "channel") throw BadArgument{"midi valid [yes|no] | midi channel TRACK N"};
    if (!s.midi.valid) { err = "no MIDI settings"; return false; }
    return eq(s.midi.trackChannel[a.track(2)], a.number(3));
  }
  if (w == "playhead" || w == "follows") {
    const bool all = w == "follows";
    const int start = all ? 0 : a.track(), end = all ? 16 : start + 1;
    const int tol = all ? a.number(1, 1) : a.number(3, 0);
    for (int i = start; i < end; i++) {
      const int got = s.playhead.trackStep(i), want = all ? d.playStep(i) : a.number(2);
      if (want < 0 || want >= 16) throw BadArgument{"step outside 0..15"};
      const int diff = std::abs(got - want);
      if (std::min(diff, 16 - diff) > tol) {
        err = "track " + std::to_string(i) + " shows " + std::to_string(got) + ", expected " + std::to_string(want);
        return false;
      }
    }
    return true;
  }
  if (w == "moved" || w == "idle") {
    bool moved = false;
    for (int i = 0; i < 16; ++i) moved |= s.playhead.trackStep(i) != marked_[i];
    return eq(moved, w == "moved");
  }
  if (w == "noteon") {
    const auto& note = s.notes[a.track()];
    if (note.lastOn < 0) { err = "no note-on heard"; return false; }
    return l.args.size() == 2 || eq(note.note, a.number(2));
  }
  if (w == "stat" || w == "device") {
    const auto& st = s.stats;
    const auto& name = a.at(1);
    const int want = a.number(3);
    const auto& op = a.at(2);
    using Counter = std::pair<const char*, uint64_t>;
    const Counter stats[] = {{"framesIn", st.framesIn}, {"framesOut", st.framesOut}, {"unknownFrames", st.unknownFrames},
                             {"malformedFrames", st.malformedFrames}, {"banksReceived", st.banksReceived},
                             {"bankRequests", st.bankRequests}, {"refetches", st.refetches}, {"editsApplied", st.editsApplied},
                             {"partsReceived", st.partsReceived}, {"revision", s.revision}, {"bankRevision", s.bankRevision}};
    const Counter device[] = {{"banksent", d.banksSent()}, {"bankstarts", d.bankStarts()},
                              {"live", d.sessionLive()}, {"hostframes", d.hostLog().size()}};
    auto compare = [&](const auto& counters) {
      for (auto [key, got] : counters) {
        if (name != key) continue;
        if (cmp(got, op, want)) return true;
        err = name + " is " + std::to_string(got);
        return false;
      }
      err = "unknown " + w + " counter " + name;
      return false;
    };
    return w == "stat" ? compare(stats) : compare(device);
  }
  if (w == "ui") return !uiExpect || uiExpect({l.args.begin() + 1, l.args.end()}, err);
  err = "unknown expectation " + w;
  return false;
}

}  // namespace opz::sim
