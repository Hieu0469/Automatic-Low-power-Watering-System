#pragma once
#include "AppConfig.h"
#include "DHT22.h"
#include "SoilSensor.h"
#include "RadioLink.h"
/** @brief Reads both sensors independently and records their validity flags. */
class SensorService {
  public:
    void begin();
    RadioFrame read();

  private:
    DHT22Driver dht_{AppConfig::kDhtPin};
    SoilSensor soil_;
};
