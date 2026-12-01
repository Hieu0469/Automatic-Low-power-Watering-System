#include "RadioLink.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#if __has_include("RadioSettings.h")
#include "RadioSettings.h"
#else
#include "RadioSettings.example.h"
#endif
namespace {
QueueHandle_t inbox;
const uint8_t *peerMac;
bool motorSide;

void onReceive(const uint8_t *sender, const uint8_t *bytes, int length) {
    if (length != sizeof(RadioFrame) || memcmp(sender, peerMac, 6) != 0)
        return;
    RadioEvent event{};
    memcpy(&event.frame, bytes, sizeof(event.frame));
    const bool validKind = motorSide ? event.frame.kind == RadioFrame::Measurement ||
                                           event.frame.kind == RadioFrame::PumpState
                                     : event.frame.kind == RadioFrame::Command;
    if (event.frame.version != 2 || !validKind || !event.frame.boot)
        return;
    event.receivedMs = millis();
    xQueueSend(inbox, &event, 0);
}
} // namespace
bool RadioLink::begin(bool motor) {
    if (!WiFi.mode(WIFI_STA))
        return false;
    peerMac = motor ? RadioSettings::sensorMac : RadioSettings::motorMac;
    motorSide = motor;
    Serial.printf("[Radio] %s STA MAC=%s configured channel=%u\n", motor ? "motor" : "sensor",
                  WiFi.macAddress().c_str(), RadioSettings::channel);
    const uint8_t empty[6]{};
    if (!memcmp(peerMac, empty, 6) || (peerMac[0] & 1)) {
        Serial.println("[Radio] Set peer MAC in include/RadioSettings.h");
        return false;
    }
    inbox = xQueueCreate(8, sizeof(RadioEvent));
    if (!inbox || esp_wifi_set_channel(RadioSettings::channel, WIFI_SECOND_CHAN_NONE) != ESP_OK ||
        esp_now_init() != ESP_OK)
        return false;
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, peerMac, 6);
    peer.ifidx = WIFI_IF_STA;
    peer.channel = 0; // Use current STA channel, including after association with hotspot.
    return esp_now_add_peer(&peer) == ESP_OK && esp_now_register_recv_cb(onReceive) == ESP_OK;
}
bool RadioLink::send(const RadioFrame &frame) {
    return esp_now_send(peerMac, reinterpret_cast<const uint8_t *>(&frame), sizeof(frame)) ==
           ESP_OK;
}
bool RadioLink::receive(RadioEvent &event, uint32_t waitMs) {
    return xQueueReceive(inbox, &event, pdMS_TO_TICKS(waitMs)) == pdTRUE;
}
