#include "SensorApp.h"
static SensorApp app;
void setup() {
    app.begin();
}
void loop() {
    app.tick();
}
