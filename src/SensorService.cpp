#include "SensorService.h"

void SensorService::begin() {
    dht_.begin();
    soil_.begin();
}
RadioFrame SensorService::read() {
    RadioFrame frame;
    const SoilReading soil = soil_.read();
    frame.soilRaw = soil.raw;
    if (soil.valid) {
        frame.flags |= RadioFrame::SoilValid;
        frame.soilPct = soil.moisturePct;
    }
    if (dht_.read()) {
        frame.flags |= RadioFrame::DhtValid;
        frame.temperatureC = dht_.temperature();
        frame.humidityPct = dht_.humidity();
    }
    return frame;
}
