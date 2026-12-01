#include "WateringDecision.h"
#include "AppConfig.h"

namespace {
constexpr uint32_t kSensorTimeoutMs = 3 * AppConfig::kSensorIntervalMs;

/** @brief Compare wrapping sequence numbers within one sensor boot. */
bool newer(uint32_t candidate, uint32_t previous) {
    const uint32_t difference = candidate - previous;
    return difference && difference < 0x80000000u;
}

bool inRange(float value, float low, float high) {
    return isfinite(value) && value >= low && value <= high;
}
} // namespace

bool WateringDecision::begin() {
    telemetry_ = xQueueCreate(1, sizeof(TelemetrySnapshot));
    pumpStates_ = xQueueCreate(8, sizeof(PumpSnapshot));
    return telemetry_ && pumpStates_ &&
           xTaskCreate(taskEntry, "RemoteSensor", 4096, this, 1, nullptr) == pdPASS;
}

bool WateringDecision::pollTelemetry(TelemetrySnapshot &sample) {
    return xQueueReceive(telemetry_, &sample, 0) == pdTRUE;
}

bool WateringDecision::pollPumpState(PumpSnapshot &state) {
    return xQueueReceive(pumpStates_, &state, 0) == pdTRUE;
}

void WateringDecision::taskEntry(void *context) {
    static_cast<WateringDecision *>(context)->run();
}

void WateringDecision::invalidate(const char *error) {
    policy_.reset();
    tank_.invalidate();
    soilEma_ = NAN;
    TelemetrySnapshot sample;
    sample.error = error;
    sample.uptimeMs = millis();
    sample.noWaterAlert = tank_.alertActive();
    xQueueOverwrite(telemetry_, &sample);
    Serial.printf("[S3] %s\n", error);
}

void WateringDecision::run() {
    uint32_t boot = 0;
    uint32_t sequence = 0;
    uint32_t lastReceived = millis();
    uint32_t lastRunCount = 0;
    uint32_t pendingRunMs = 0;
    uint32_t lastWateringCount = 0;
    bool pumpKnown = false;
    bool pumpOn = false;
    bool timedOut = false;
    RadioFrame command;
    invalidate("sensor_waiting");

    for (;;) {
        RadioEvent event;
        const bool received = RadioLink::receive(event, 100);
        const uint32_t now = millis();
        if (!timedOut && now - lastReceived >= kSensorTimeoutMs) {
            invalidate("sensor_timeout");
            timedOut = true;
        }
        if (!received || now - event.receivedMs >= kSensorTimeoutMs)
            continue;
        const RadioFrame &frame = event.frame;
        if (frame.kind == RadioFrame::PumpState) {
            if (frame.boot != boot || !boot || newer(frame.sequence, sequence) ||
                frame.wateringCount < lastWateringCount)
                continue;
            const bool actualOn = (frame.flags & RadioFrame::PumpOn) != 0;
            if (frame.wateringCount > lastRunCount && !actualOn && frame.lastRunMs > 0 &&
                frame.lastRunMs <= AppConfig::kMaxWaterTimeMs) {
                lastRunCount = frame.wateringCount;
                pendingRunMs = frame.lastRunMs;
            }
            if (!pumpKnown || actualOn != pumpOn || frame.wateringCount != lastWateringCount) {
                pumpKnown = true;
                pumpOn = actualOn;
                lastWateringCount = frame.wateringCount;
                PumpSnapshot state{pumpOn, lastWateringCount, now};
                xQueueSendToBack(pumpStates_, &state, 0);
            }
            continue;
        }
        const bool sameBoot = boot == frame.boot;
        if (sameBoot && frame.sequence == sequence) {
            // A retransmitted measurement gets the same command, without a second decision.
            RadioLink::send(command);
            continue;
        }
        if ((sameBoot && !newer(frame.sequence, sequence)) ||
            (!sameBoot && boot != 0 && !newer(frame.boot, boot)))
            continue;
        if (!sameBoot) {
            policy_.reset();
            tank_.invalidate();
            soilEma_ = NAN;
            lastRunCount = 0;
            pendingRunMs = 0;
            lastWateringCount = 0;
            pumpKnown = false;
        }
        boot = frame.boot;
        sequence = frame.sequence;
        lastReceived = event.receivedMs;
        timedOut = false;
        if (frame.wateringCount > lastRunCount && frame.lastRunMs > 0 &&
            frame.lastRunMs <= AppConfig::kMaxWaterTimeMs) {
            lastRunCount = frame.wateringCount;
            pendingRunMs = frame.lastRunMs;
        }
        // Every measurement also carries an actual pump snapshot. It repairs a
        // dropped PumpState frame without inferring a state from the command.
        const bool measuredPumpOn = (frame.reserved & RadioFrame::PumpOn) != 0;
        if (!pumpKnown || measuredPumpOn != pumpOn ||
            frame.wateringCount != lastWateringCount) {
            pumpKnown = true;
            pumpOn = measuredPumpOn;
            lastWateringCount = frame.wateringCount;
            PumpSnapshot state{pumpOn, lastWateringCount, now};
            xQueueSendToBack(pumpStates_, &state, 0);
        }
        command = RadioFrame{};
        command.kind = RadioFrame::Command;
        command.boot = boot;
        command.sequence = sequence;
        command.pumpDurationMs = apply(frame, pendingRunMs);
        pendingRunMs = 0;
        RadioLink::send(command);
        Serial.printf("[S3] seq=%lu command=%lu ms\n", (unsigned long)sequence,
                      (unsigned long)command.pumpDurationMs);
    }
}

uint32_t WateringDecision::apply(const RadioFrame &frame, uint32_t lastPumpMs) {
    if (!(frame.flags & RadioFrame::SoilValid) || frame.soilRaw < 0 || frame.soilRaw > 4095 ||
        !inRange(frame.soilPct, 0, 100)) {
        invalidate("soil");
        return 0;
    }
    if (!(frame.flags & RadioFrame::DhtValid) || !inRange(frame.temperatureC, -40, 80) ||
        !inRange(frame.humidityPct, 0, 100)) {
        invalidate("dht");
        return 0;
    }
    if (frame.flags & RadioFrame::Simulated) {
        // Explicit USB test mode exercises S3 -> Dev commands with any saved fuzzy rules.
        constexpr uint32_t kTestPulseMs = 1000;
        const uint32_t durationMs = frame.soilPct <= 10.0f ? kTestPulseMs : 0;
        policy_.reset();
        tank_.invalidate();
        soilEma_ = NAN;
        TelemetrySnapshot sample;
        sample.sensorValid = true;
        sample.simulated = true;
        sample.temperatureC = frame.temperatureC;
        sample.airHumidityPct = frame.humidityPct;
        sample.soilMoisturePct = frame.soilPct;
        sample.soilRaw = frame.soilRaw;
        sample.pumpCommandMs = durationMs;
        sample.uptimeMs = millis();
        xQueueOverwrite(telemetry_, &sample);
        Serial.printf("[S3] SIM soil=%.1f%% -> pump=%lu ms\n", frame.soilPct,
                      (unsigned long)durationMs);
        return durationMs;
    }
    soilEma_ = isnan(soilEma_) ? frame.soilPct
                               : AppConfig::kSoilEmaAlpha * frame.soilPct +
                                     (1 - AppConfig::kSoilEmaAlpha) * soilEma_;
    float percent;
    if (!config_.calculateWaterPercent(frame.temperatureC, frame.humidityPct, soilEma_, percent)) {
        invalidate("config_busy");
        return 0;
    }
    if (!inRange(percent, 0, 100)) {
        invalidate("fuzzy");
        return 0;
    }
    tank_.update(soilEma_, frame.soilPct, lastPumpMs);
    TelemetrySnapshot sample;
    sample.sensorValid = true;
    sample.temperatureC = frame.temperatureC;
    sample.airHumidityPct = frame.humidityPct;
    sample.soilMoisturePct = soilEma_;
    sample.soilRaw = frame.soilRaw;
    sample.uptimeMs = millis();
    sample.noWaterAlert = tank_.alertActive();
    sample.noWaterFailCount = tank_.failCount();
    sample.pumpCommandMs = policy_.update(percent * AppConfig::kMaxWaterTimeMs / 100.0f);
    xQueueOverwrite(telemetry_, &sample);
    return sample.pumpCommandMs;
}
