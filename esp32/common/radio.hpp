/* ESP-NOW radio for the ESP32 boards (vehicle, remote, injector, gateway): every board listens and sends on the same fixed channel, to everyone.
 * Which unit a frame belongs to is the frame's business (docs/architecture/link_frame.md); the radio only carries bytes and is not trusted. */
#pragma once

#include <cstddef>
#include <cstdint>

namespace sdv::esp32 {

/* Channel 13 since 2026-12-11. On the evening of 2026-12-10 the same firmware that ran clean in the morning on channel 1 had more than half of the truck's and
 * the gateway's sends refused there (and on channel 9); channels 5 and 13 were clean, 13 the cleanest (docs/studies/S17_trio_redo.md). */
constexpr uint8_t kRadioChannel = 13;

/* Called from the Wi-Fi task for every received packet: keep it short, copy and return. */
using ReceiveHandler = void (*)(const uint8_t* uncheckedData, size_t uncheckedSize);

/* Wi-Fi in station mode on kRadioChannel, ESP-NOW with a broadcast peer. Returns false if any step fails. */
bool radioStart(ReceiveHandler onReceive);

/* Sends one raw frame (at most 250 bytes) to everyone. True means the radio accepted it, not that anyone received it. */
bool radioSend(const uint8_t* data, size_t size);

/* Why the radio last refused a frame, as ESP-IDF names the error ("none" if it never did). */
const char* radioLastSendError();

}  // namespace sdv::esp32
