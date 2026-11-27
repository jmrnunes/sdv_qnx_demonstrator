#include "radio.hpp"

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

namespace sdv::esp32 {

namespace {

ReceiveHandler handler = nullptr;
esp_err_t lastSendError = ESP_OK;
const uint8_t kBroadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

void onPacket(const uint8_t* /*sender*/, const uint8_t* uncheckedData, int uncheckedSize)
{
    if (handler != nullptr && uncheckedSize > 0) {
        handler(uncheckedData, static_cast<size_t>(uncheckedSize));
    }
}

}  // namespace

bool radioStart(ReceiveHandler onReceive)
{
    handler = onReceive;
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    if (esp_wifi_set_channel(kRadioChannel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        return false;
    }
    if (esp_now_init() != ESP_OK) {
        return false;
    }
    esp_now_peer_info_t peer = {};
    for (size_t i = 0; i < 6; ++i) {
        peer.peer_addr[i] = kBroadcast[i];
    }
    peer.channel = 0;  // the current channel
    peer.encrypt = false;
    if (esp_now_add_peer(&peer) != ESP_OK) {
        return false;
    }
    return esp_now_register_recv_cb(onPacket) == ESP_OK;
}

bool radioSend(const uint8_t* data, size_t size)
{
    const esp_err_t result = esp_now_send(kBroadcast, data, size);
    if (result != ESP_OK) {
        lastSendError = result;
    }
    return result == ESP_OK;
}

const char* radioLastSendError()
{
    return lastSendError == ESP_OK ? "none" : esp_err_to_name(lastSendError);
}

}  // namespace sdv::esp32
