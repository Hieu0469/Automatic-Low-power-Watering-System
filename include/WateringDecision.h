#pragma once
#include "ConfigService.h"
#include "RadioLink.h"
#include "TankMonitor.h"
#include "Telemetry.h"
#include "WateringPolicy.h"

/** @brief Consumes fresh remote measurements independently of broker/network stalls. */
class WateringDecision {
  public:
    explicit WateringDecision(ConfigService &config) : config_(config) {}
    bool begin();
    bool pollTelemetry(TelemetrySnapshot &sample);
    bool pollPumpState(PumpSnapshot &state);

  private:
    static void taskEntry(void *context);
    void run();
    uint32_t apply(const RadioFrame &frame, uint32_t lastPumpMs);
    void invalidate(const char *error);
    ConfigService &config_;
    WateringPolicy policy_;
    TankMonitor tank_;
    float soilEma_ = NAN;
    QueueHandle_t telemetry_ = nullptr;
    QueueHandle_t pumpStates_ = nullptr;
};
