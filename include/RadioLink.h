#pragma once
#include <Arduino.h>
#include <freertos/queue.h>

/** @brief ESP-NOW v2. Commands reference a sensor boot and sample sequence. */
struct RadioFrame {
    enum : uint8_t {
        Measurement = 1,
        Command = 2,
        PumpState = 3,
        SoilValid = 1,
        DhtValid = 2,
        Simulated = 4,
        PumpOn = 1
    };
    uint8_t version = 2;
    uint8_t kind = Measurement;
    uint8_t flags = 0;
    uint8_t reserved = 0; ///< Measurement snapshot: PumpOn bit from the Dev board.
    uint32_t boot = 0; ///< Persistent sensor boot counter.
    uint32_t sequence = 0;
    int32_t soilRaw = 0;
    float temperatureC = 0;
    float humidityPct = 0;
    float soilPct = 0;
    uint32_t pumpDurationMs = 0; ///< Command only; zero means stop.
    uint32_t wateringCount = 0;  ///< Sensor's actual completed pump pulses.
    uint32_t lastRunMs = 0;      ///< Actual duration of most recent pulse.
};
static_assert(sizeof(RadioFrame) == 40, "ESP-NOW v2 layout");

/** @brief Timestamp at reception so queued samples cannot outlive the link timeout. */
struct RadioEvent {
    RadioFrame frame;
    uint32_t receivedMs;
};

/** @brief Single paired ESP-NOW link per board. Callback only copies to a FreeRTOS queue. */
namespace RadioLink {
/** @brief Start the STA radio and register the opposite board as a peer. */
bool begin(bool motor);
/** @return Whether the frame was queued by ESP-NOW. Delivery is confirmed separately by ACK. */
bool send(const RadioFrame &frame);
/** @brief Retrieve a matching peer frame within the given wait time. */
bool receive(RadioEvent &event, uint32_t waitMs = 0);
} // namespace RadioLink
