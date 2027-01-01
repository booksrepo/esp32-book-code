void sensorTask(void *parameter) {
  for (;;) {                                  // A task never returns
    // read sensors, update values...
    vTaskDelay(pdMS_TO_TICKS(1000));          // Sleep for one second, without blocking others
  }
}

void setup() {
  Serial.begin(115200);
  // function, name, stack size (bytes), parameter, priority, handle, core
  xTaskCreatePinnedToCore(sensorTask, "sensor", 4096, NULL, 1, NULL, 1);
}

void loop() {
  // The rest of your program continues here
}
