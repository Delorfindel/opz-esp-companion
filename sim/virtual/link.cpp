// SPDX-License-Identifier: MIT
#include "virtual/link.h"

#include <algorithm>

namespace opz::sim {

VirtualLink::VirtualLink(VirtualOpz& dev, const LinkConfig& cfg)
    : dev_(dev), cfg_(cfg), rng_(cfg.seed * 977 + 3), devBuf_(4096), devParser_(devBuf_.data(), devBuf_.size(), devHandler_),
      devDec_(devParser_) {
  devHandler_.l = this;
}

void VirtualLink::searching(double now) {
  if (comp_) comp_->setLinkState(LinkState::Searching, now);
}

void VirtualLink::linkUp(double now) {
  if (linked_ || connecting_) return;
  connecting_ = true;
  linkAt_ = now + cfg_.connectDelay;
  if (comp_) comp_->setLinkState(LinkState::Connecting, now);
}

void VirtualLink::linkDown(double now) {
  bool was = linked_ || connecting_;
  linked_ = connecting_ = false;
  queue_.clear();
  lastAt_[0] = lastAt_[1] = 0;
  if (dec_) dec_->reset();
  devDec_.reset();
  if (comp_ && was) comp_->setLinkState(LinkState::Lost, now);
}

bool VirtualLink::sendSysEx(const uint8_t* frame, size_t len) {
  hostFrames_.emplace_back(frame, frame + len);
  if (!linked_) {
    stats_.framesRejected++;
    return false;
  }
  ship(false, hostFrames_.back(), curNow_);
  return true;
}

void VirtualLink::injectToHost(const Bytes& packet, double at) { queue_.emplace(at, Item{true, packet}); }

void VirtualLink::ship(bool down, const Bytes& msg, double at) {
  if (cfg_.mode == LinkMode::Ble) {
    struct Delivery { VirtualLink& link; bool down; double at; } delivery{*this, down, at};
    auto emit = [](void* ctx, const uint8_t* p, size_t n) {
      auto& dest = *static_cast<Delivery*>(ctx);
      dest.link.post(dest.down, Bytes(p, p + n), dest.at);
      return true;
    };
    size_t maxPacket = cfg_.mtu > 8 ? cfg_.mtu - 3 : 5;
    if (cfg_.randomMtu && maxPacket > 8) maxPacket = (size_t)rng_.range(8, (int)maxPacket);
    bleMidiEncode(msg.data(), msg.size(), maxPacket, (uint16_t)((uint64_t)(at * 1000) & 0x1FFF), emit, &delivery);
  } else if (cfg_.plainChunk == 0) {
    post(down, msg, at);
  } else {
    for (size_t i = 0; i < msg.size();) {
      size_t n = std::min<size_t>(msg.size() - i, (size_t)rng_.range(1, (int)cfg_.plainChunk));
      post(down, Bytes(msg.begin() + i, msg.begin() + i + n), at);
      i += n;
    }
  }
}

void VirtualLink::post(bool down, Bytes data, double at) {
  const FaultSpec& f = down ? cfg_.down : cfg_.up;
  (down ? stats_.packetsDown : stats_.packetsUp)++;
  if (rng_.chance(f.drop)) { stats_.dropped++; return; }
  if (rng_.chance(f.corrupt) && !data.empty()) {
    data[rng_.below((uint32_t)data.size())] = (uint8_t)rng_.below(256);
    stats_.corrupted++;
  }
  int copies = 1;
  if (rng_.chance(f.dup)) { copies = 2; stats_.duplicated++; }
  for (int c = 0; c < copies; c++) {
    double t = at + cfg_.latency + cfg_.jitter * rng_.unit();
    int d = down ? 0 : 1;
    if (rng_.chance(f.delay)) {
      t += f.delayMax * rng_.unit();
      stats_.delayed++;  // overtaken by later packets: not folded into the monotonic floor
    } else {
      t = std::max(t, lastAt_[d] + (cfg_.mode == LinkMode::Ble ? cfg_.packetGap : 0.0));
      lastAt_[d] = t;
    }
    queue_.emplace(t, Item{down, c + 1 == copies ? std::move(data) : data});
  }
}

void VirtualLink::deliver(const Item& it, double now) {
  if (it.down) {
    if (!comp_) return;
    if (cfg_.mode == LinkMode::Ble) dec_->onPacket(it.data.data(), it.data.size());
    else comp_->onMidiBytes(it.data.data(), it.data.size(), now);
  } else {
    if (cfg_.mode == LinkMode::Ble) devDec_.onPacket(it.data.data(), it.data.size());
    else devParser_.feed(it.data.data(), it.data.size());
  }
}

void VirtualLink::pump(double now) {
  curNow_ = now;
  if (connecting_ && now >= linkAt_) {
    connecting_ = false;
    linked_ = true;
    if (comp_) comp_->setLinkState(LinkState::Linked, now);
  }
  // Device first, then deliveries: a packet posted with zero latency is still delivered in this pump.
  dev_.advance(now);
  std::vector<TimedMsg> out;
  dev_.drain(now, out);
  if (linked_)
    for (auto& m : out) ship(true, m.bytes, m.at);
  while (!queue_.empty() && queue_.begin()->first <= now) {
    Item it = std::move(queue_.begin()->second);
    queue_.erase(queue_.begin());
    if (!linked_) continue;
    deliver(it, now);
  }
}

}  // namespace opz::sim
