#pragma once
#include <stdint.h>
/** @file RadioSettings.example.h @brief Copy to RadioSettings.h and fill both Wi-Fi STA MACs. */
namespace RadioSettings {
constexpr uint8_t sensorMac[6] = {};
constexpr uint8_t motorMac[6] = {};
constexpr uint8_t channel = 1; ///< Set to the motor hotspot's 2.4 GHz channel.
} // namespace RadioSettings
