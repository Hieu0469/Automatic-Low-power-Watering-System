#pragma once
#include "PumpController.h"
#include "SensorService.h"
/** @brief Reads sensors and executes one fresh command per measurement. */
class SensorApp {
  public:
    void begin();
    void tick();

  private:
    /** @brief Parse optional USB Serial test input without blocking ESP-NOW. */
    void pollSimulationInput();
    void applySimulationCommand(const char *line);
    void stopSimulation();
    void publishPumpState(bool on);
    void handleCommand(const RadioFrame &frame);
    SensorService sensors_;
    PumpController pump_;
    uint32_t boot_ = 0;
    uint32_t sequence_ = 0;
    uint32_t sampleMs_ = 0;
    uint32_t nextSampleMs_ = 0;
    uint32_t retryMs_ = 0;
    uint32_t lastRunMs_ = 0;
    uint32_t wateringCount_ = 0;
    bool pumpOn_ = false;
    bool commandApplied_ = false;
    unsigned retries_ = 0;
    RadioFrame sample_;
    char serialLine_[64] = {};
    uint8_t serialLength_ = 0;
    float simulatedTempC_ = 0;
    float simulatedHumidityPct_ = 0;
    float simulatedSoilPct_ = 0;
    uint32_t simulationLeaseMs_ = 0;
    bool simulationActive_ = false;
    bool ready_ = false;
};
