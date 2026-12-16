// SPDX-License-Identifier: MIT
#include "usb_midi.h"

#include <cstdio>
#include <cstring>

namespace opz_desktop {
namespace {

bool matches(MIDIObjectRef object, CFStringRef property, CFStringRef expected) {
  CFStringRef actual = nullptr;
  if (MIDIObjectGetStringProperty(object, property, &actual) != noErr || !actual) return false;
  const bool equal = CFStringCompare(actual, expected, kCFCompareCaseInsensitive) == kCFCompareEqualTo;
  CFRelease(actual);
  return equal;
}

bool online(MIDIObjectRef object) {
  SInt32 offline = 0;
  return object && (MIDIObjectGetIntegerProperty(object, kMIDIPropertyOffline, &offline) != noErr || !offline);
}

bool check(OSStatus status, const char* operation) {
  if (status == noErr) return true;
  fprintf(stderr, "CoreMIDI: %s (%d)\n", operation, static_cast<int>(status));
  return false;
}

}  // namespace

UsbMidi::UsbMidi()
    : bank_(opz::kBankSize), scratch_(opz::kBankSize),
      compressed_(opz::kCompressedBankMax), sysex_(opz::kSysexMax),
      companion_({bank_.data(), scratch_.data(), compressed_.data(), compressed_.size(),
                  sysex_.data(), sysex_.size()}, *this) {}

UsbMidi::~UsbMidi() {
  detach();
  if (input_) MIDIPortDispose(input_);
  if (output_) MIDIPortDispose(output_);
  if (client_) MIDIClientDispose(client_);
}

// The MIDI 1.0 byte interface carries SysEx fragments directly to the shared parser.
bool UsbMidi::open() {
  return check(MIDIClientCreate(CFSTR("OP-Z Companion"), nullptr, nullptr, &client_), "create client") &&
         check(MIDIInputPortCreate(client_, CFSTR("OP-Z USB input"), read, this, &input_), "create input") &&
         check(MIDIOutputPortCreate(client_, CFSTR("OP-Z USB output"), &output_), "create output");
}

void UsbMidi::detach() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    receiving_ = false;
    pendingSize_ = 0;
    overflow_ = false;
  }
  if (source_) MIDIPortDisconnectSource(input_, source_);
  source_ = destination_ = 0;
}

void UsbMidi::scan(double now) {
  MIDIEndpointRef source = 0, destination = 0;
  size_t pairs = 0;
  for (ItemCount i = 0; i < MIDIGetNumberOfDevices(); ++i) {
    const auto device = MIDIGetDevice(i);
    if (!online(device) ||
        !matches(device, kMIDIPropertyDriverOwner, CFSTR("com.apple.AppleMIDIUSBDriver")) ||
        !matches(device, kMIDIPropertyModel, CFSTR("OP-Z"))) continue;
    for (ItemCount j = 0; j < MIDIDeviceGetNumberOfEntities(device); ++j) {
      const auto entity = MIDIDeviceGetEntity(device, j);
      if (!online(entity) || MIDIEntityGetNumberOfSources(entity) != 1 ||
          MIDIEntityGetNumberOfDestinations(entity) != 1) continue;
      const auto input = MIDIEntityGetSource(entity, 0);
      const auto output = MIDIEntityGetDestination(entity, 0);
      if (!online(input) || !online(output)) continue;
      source = input;
      destination = output;
      ++pairs;
    }
  }

  if (pairs > 1 && !ambiguous_) fprintf(stderr, "Connect only one OP-Z over USB.\n");
  ambiguous_ = pairs > 1;
  if (pairs == 1 && source == source_ && destination == destination_) return;
  const bool wasAttached = source_ != 0;
  detach();
  companion_.setLinkState(wasAttached ? opz::LinkState::Lost : opz::LinkState::Searching, now);
  if (pairs != 1) return;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    ++generation_;
    receiving_ = true;
  }
  if (!check(MIDIPortConnectSource(input_, source, reinterpret_cast<void*>(generation_)), "connect OP-Z USB input")) {
    detach();
    return;
  }
  source_ = source;
  destination_ = destination;
  companion_.setLinkState(opz::LinkState::Linked, now);
  puts("OP-Z USB MIDI attached.");
}

void UsbMidi::read(const MIDIPacketList* packets, void* context, void* connection) {
  auto& self = *static_cast<UsbMidi*>(context);
  std::lock_guard<std::mutex> lock(self.mutex_);
  if (!self.receiving_ || self.overflow_ || reinterpret_cast<uintptr_t>(connection) != self.generation_) return;
  const MIDIPacket* packet = &packets->packet[0];
  for (UInt32 i = 0; i < packets->numPackets; ++i, packet = MIDIPacketNext(packet)) {
    if (packet->length > self.pending_.size() - self.pendingSize_) {
      self.overflow_ = true;
      return;
    }
    // CoreMIDI stores packet data inline, including packets longer than 256 bytes.
    const auto* bytes = reinterpret_cast<const uint8_t*>(packet) + offsetof(MIDIPacket, data);
    std::memcpy(self.pending_.data() + self.pendingSize_, bytes, packet->length);
    self.pendingSize_ += packet->length;
  }
}

void UsbMidi::step(double now) {
  if (now >= nextScan_) {
    scan(now);
    nextScan_ = now + 0.25;
  }

  size_t size;
  bool overflow;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    overflow = overflow_;
    size = overflow ? 0 : pendingSize_;
    std::memcpy(drain_.data(), pending_.data(), size);
    pendingSize_ = 0;
    overflow_ = false;
  }
  if (overflow) {
    fprintf(stderr, "CoreMIDI input queue overflow. Restarting StateSync.\n");
    detach();
    companion_.setLinkState(opz::LinkState::Lost, now);
    nextScan_ = now;
  }
  if (size) companion_.onMidiBytes(drain_.data(), size, now);
  companion_.tick(now);
}

bool UsbMidi::sendSysEx(const uint8_t* frame, size_t len) {
  if (!destination_) return false;
  MIDIPacketList list;
  auto* packet = MIDIPacketListInit(&list);
  return MIDIPacketListAdd(&list, sizeof list, packet, 0, len, frame) &&
         check(MIDISend(output_, destination_, &list), "send StateSync message");
}

}  // namespace opz_desktop
