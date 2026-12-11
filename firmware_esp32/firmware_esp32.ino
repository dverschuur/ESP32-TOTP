#include <Arduino.h>

#include "input.h"
#include "tasks.h"

namespace {

bool ready;

}  // namespace

void setup() {
  ready = token::start_tasks();
}

void loop() {
  if (!ready) {
    token::show_rgb((millis() / 250) % 2 ? token::Rgb::OFF : token::Rgb::RED);
  }
  delay(50);
}
