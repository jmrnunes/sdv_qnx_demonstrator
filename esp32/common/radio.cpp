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
    /* The Wi-Fi modem's default power save puts the radio to sleep and wakes it in a cycle of its own: sends then fail or wait and frames arrive late and in bunches
       (the gateway counted 3 in 4 of the safety core's commands as not sent on 2026-12-08). ESP-NOW needs the radio awake all the time. */
    if (esp_wifi_set_ps(WIFI_PS_NONE) != ESP_OK) {
        return false;
    }
    /* The channel is fixed with the promiscuous mode on, the way that sets it whatever the board did before. */
    if ((esp_wifi_set_promiscuous(true) != ESP_OK) || (esp_wifi_set_channel(kRadioChannel, WIFI_SECOND_CHAN_NONE) != ESP_OK) || (esp_wifi_set_promiscuous(false) != ESP_OK)) {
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
