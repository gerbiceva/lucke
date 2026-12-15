#include "Core/Engine.h"
#include "Fixtures/BobiStrip.h"

Engine engine;

void setup() {
  engine.setDefaultWifi("Ledique", "dasenebipovezau");
  engine.addFixture<Fixtures::BobiStrip<7>>(30, "Debug");
  engine.init();
}

void loop() { vTaskDelete(nullptr); }
