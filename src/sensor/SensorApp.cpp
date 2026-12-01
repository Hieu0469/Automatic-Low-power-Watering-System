#include "SensorApp.h"
#include <Preferences.h>

namespace {
constexpr uint32_t kSimulationLeaseMs = 15000;
}

void SensorApp::begin() {
    Serial.begin(9600);
    // Keep the relay inactive even if radio or NVS initialization fails.
    pinMode(AppConfig::kPumpPin, OUTPUT);
    digitalWrite(AppConfig::kPumpPin, LOW);
    pinMode(AppConfig::kPumpIndicatorPin, OUTPUT);
    digitalWrite(AppConfig::kPumpIndicatorPin, LOW);
    if (!RadioLink::begin(false) || !pump_.begin())
        return;
    Preferences prefs;
    if (!prefs.begin("sensor-radio", false))
        return;
    boot_ = prefs.getUInt("boot", 0) + 1;
    if (!boot_ || prefs.putUInt("boot", boot_) != sizeof(boot_))
        return;
    sensors_.begin();
    ready_ = true;
}

void SensorApp::publishPumpState(bool on) {
    RadioFrame state;
    state.kind = RadioFrame::PumpState;
    state.boot = boot_;
    state.sequence = sequence_;
    state.flags = on ? RadioFrame::PumpOn : 0;
    state.wateringCount = wateringCount_;
    state.lastRunMs = lastRunMs_;
    // State has no application ACK; repeat the same idempotent snapshot.
    for (unsigned i = 0; i < 3; ++i)
        RadioLink::send(state);
}

void SensorApp::handleCommand(const RadioFrame &frame) {
    if (frame.boot != boot_ || frame.sequence != sequence_)
        return;
    // A positive command expires after 3 seconds and is only executed once.
    if (frame.pumpDurationMs != 0 && (commandApplied_ || millis() - sampleMs_ > 3000 ||
                                      frame.pumpDurationMs < AppConfig::kMinPumpTimeMs ||
                                      frame.pumpDurationMs > AppConfig::kMaxWaterTimeMs))
        return;
    if (!commandApplied_) {
        commandApplied_ = true;
        pump_.request(frame.pumpDurationMs);
        Serial.printf("[Sensor] seq=%lu command=%lu ms\n", (unsigned long)sequence_,
                      (unsigned long)frame.pumpDurationMs);
    }
    publishPumpState(pumpOn_);
}

void SensorApp::stopSimulation() {
    if (!simulationActive_)
        return;
    simulationActive_ = false;
    commandApplied_ = true; // Reject any late positive command for the last simulated sample.
    pump_.request(0);
    // Invalidate immediately so S3 resets its watering policy.
    nextSampleMs_ = 0;
    Serial.println("[Sim] STOP; pump off");
}

void SensorApp::applySimulationCommand(const char *line) {
    if (strcmp(line, "SIM STOP") == 0) {
        stopSimulation();
        return;
    }
    float temp, humidity, soil;
    char extra;
    if (sscanf(line, "SIM %f %f %f %c", &temp, &humidity, &soil, &extra) != 3 ||
        !isfinite(temp) || temp < -40 || temp > 80 || !isfinite(humidity) ||
        humidity < 0 || humidity > 100 || !isfinite(soil) || soil < 0 || soil > 100) {
        Serial.println("[Sim] Use: SIM <tempC> <humidityPct> <soilPct> or SIM STOP");
        return;
    }
    const bool changed = !simulationActive_ || temp != simulatedTempC_ ||
                         humidity != simulatedHumidityPct_ || soil != simulatedSoilPct_;
    simulatedTempC_ = temp;
    simulatedHumidityPct_ = humidity;
    simulatedSoilPct_ = soil;
    simulationActive_ = true;
    simulationLeaseMs_ = millis();
    if (changed) {
        nextSampleMs_ = 0;
        Serial.printf("[Sim] temp=%.1f hum=%.1f soil=%.1f%%\n", temp, humidity, soil);
    }
}

void SensorApp::pollSimulationInput() {
    while (Serial.available()) {
        const char c = (char)Serial.read();
        if (c == '\r')
            continue;
        if (c == '\n') {
            serialLine_[serialLength_] = '\0';
            if (serialLength_)
                applySimulationCommand(serialLine_);
            serialLength_ = 0;
        } else if (serialLength_ < sizeof(serialLine_) - 1) {
            serialLine_[serialLength_++] = c;
        } else {
            serialLength_ = 0;
            Serial.println("[Sim] Input too long");
        }
    }
}

void SensorApp::tick() {
    if (!ready_) {
        delay(1000);
        return;
    }
    pollSimulationInput();
    const uint32_t now = millis();
    if (simulationActive_ && now - simulationLeaseMs_ >= kSimulationLeaseMs)
        stopSimulation();
    if ((int32_t)(now - nextSampleMs_) >= 0) {
        if (simulationActive_) {
            sample_ = RadioFrame{};
            sample_.flags = RadioFrame::SoilValid | RadioFrame::DhtValid |
                            RadioFrame::Simulated;
            sample_.temperatureC = simulatedTempC_;
            sample_.humidityPct = simulatedHumidityPct_;
            sample_.soilPct = simulatedSoilPct_;
            // The raw ADC is illustrative; control uses the percentage.
            sample_.soilRaw = 2800 - (int)(simulatedSoilPct_ * 16);
        } else {
            sample_ = sensors_.read();
        }
        sample_.boot = boot_;
        sample_.sequence = ++sequence_;
        sample_.wateringCount = wateringCount_;
        sample_.lastRunMs = lastRunMs_;
        sample_.reserved = pumpOn_ ? RadioFrame::PumpOn : 0;
        sampleMs_ = now;
        nextSampleMs_ = now + AppConfig::kSensorIntervalMs;
        retryMs_ = now;
        commandApplied_ = false;
        retries_ = 0;
    }
    if (!commandApplied_ && retries_ < 6 && (int32_t)(now - retryMs_) >= 0) {
        const bool queued = RadioLink::send(sample_);
        ++retries_;
        retryMs_ = now + 350;
        Serial.printf("[Sensor] seq=%lu flags=%u send=%u queued=%d\n",
                      (unsigned long)sequence_, sample_.flags, retries_, queued);
    }
    RadioEvent event;
    if (RadioLink::receive(event, 20))
        handleCommand(event.frame);
    PumpSnapshot state;
    while (pump_.pollState(state)) {
        pumpOn_ = state.pumpOn;
        wateringCount_ = state.wateringCount;
        if (sequence_)
            publishPumpState(pumpOn_);
    }
    const uint32_t run = pump_.takeLastRunMs();
    if (run) {
        lastRunMs_ = run;
        publishPumpState(false);
    }
}
