/* The hand-over of received radio packets from the Wi-Fi task to the main loop, for the ESP32 firmwares: a queue with static storage, so nothing is allocated
 * while running. The bytes are not looked at here: they stay unchecked until whoever takes them out checks them. */
#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "frame.hpp"

namespace sdv::esp32 {

struct RadioItem {
    uint32_t receivedAtUs;   // when the receive handler had it, if the caller gave the time (0 otherwise)
    uint8_t uncheckedSize;
    std::array<uint8_t, sdv::link::kMaxRawSize> uncheckedBytes;
};

class RadioQueue {
public:
    static constexpr size_t kDepth = 16;

    /* Call once, before the radio is started. */
    bool begin()
    {
        handle_ = xQueueCreateStatic(kDepth, sizeof(RadioItem), storage_.data(), &control_);
        return handle_ != nullptr;
    }

    /* Whether a packet of this size can be a frame of ours at all. */
    static bool fits(size_t uncheckedSize) { return uncheckedSize != 0 && uncheckedSize <= sdv::link::kMaxRawSize; }

    /* From the receive handler; never waits. False if the packet cannot fit or the queue is full. `receivedAtUs`: the receiver's clock, for measurements. */
    bool push(const uint8_t* uncheckedData, size_t uncheckedSize, uint32_t receivedAtUs = 0)
    {
        if (!fits(uncheckedSize)) {
            return false;
        }
        RadioItem item;
        item.receivedAtUs = receivedAtUs;
        item.uncheckedSize = static_cast<uint8_t>(uncheckedSize);
        std::memcpy(item.uncheckedBytes.data(), uncheckedData, uncheckedSize);
        return xQueueSend(handle_, &item, 0) == pdTRUE;
    }

    /* From the main loop; false when there is nothing waiting. */
    bool pop(RadioItem& item) { return xQueueReceive(handle_, &item, 0) == pdTRUE; }

private:
    StaticQueue_t control_{};
    std::array<uint8_t, kDepth * sizeof(RadioItem)> storage_{};
    QueueHandle_t handle_ = nullptr;
};

}  // namespace sdv::esp32
