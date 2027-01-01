/*
  Project 17: Bluetooth Lamp
  A BLE server with a writable lamp characteristic and standard
  temperature and humidity characteristics that send notifications.
*/

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "DHT.h"

// ---------- Hardware ----------
#define DHTPIN 4
#define DHTTYPE DHT22
const int lampPin   = 16;
const int buttonPin = 27;
const int statusLed = 2;

// ---------- Bluetooth identifiers (GENERATE YOUR OWN custom UUIDs) ----------
#define DEVICE_NAME        "ESP32-Lamp"
#define LAMP_SERVICE_UUID  "7d1c0001-6b2e-4f55-9c1a-5a1d3a6e0a01"
#define LAMP_CHAR_UUID     "7d1c0002-6b2e-4f55-9c1a-5a1d3a6e0a01"
// Standard Bluetooth numbers
#define ENV_SERVICE_UUID   0x181A   // Environmental Sensing
#define TEMP_CHAR_UUID     0x2A6E   // Temperature, sint16, 0.01 degrees C
#define HUM_CHAR_UUID      0x2A6F   // Humidity, uint16, 0.01 percent

// ---------- Security option ----------
// false: always advertising (convenient, but anyone in range can try to connect)
// true : advertise ONLY for a minute after a long press of the button
const bool PAIRING_WINDOW_MODE = false;
const unsigned long pairingWindowMs = 60000;
const unsigned long longPressMs = 2000;

const unsigned long sensorInterval = 5000;
const unsigned long debounceDelay  = 50;

// ---------- Objects and state ----------
DHT dht(DHTPIN, DHTTYPE);

BLEServer *pServer = nullptr;
BLECharacteristic *pLamp = nullptr;
BLECharacteristic *pTemp = nullptr;
BLECharacteristic *pHum  = nullptr;

volatile bool deviceConnected = false;   // Set by callbacks
volatile bool restartAdvertising = false;
volatile int  pendingCommand = -1;       // -1 none, 0 off, 1 on, 2 toggle

bool lampOn = false;
bool advertising = false;
unsigned long advertisingUntil = 0;
unsigned long lastSensor = 0;

// ---------- Advertising control ----------
void startAdvertising() {
  BLEDevice::startAdvertising();
  advertising = true;
  Serial.println("Advertising started.");
}

void stopAdvertising() {
  BLEDevice::getAdvertising()->stop();
  advertising = false;
  Serial.println("Advertising stopped.");
}

// ---------- The lamp ----------
void setLamp(bool on, const char *source) {
  lampOn = on;
  digitalWrite(lampPin, on ? HIGH : LOW);

  uint8_t value = on ? 1 : 0;
  pLamp->setValue(&value, 1);                 // Update the readable value
  if (deviceConnected) pLamp->notify();       // Tell the phone, if one is connected

  Serial.printf("[%s] lamp %s\n", source, on ? "ON" : "OFF");
}

// ---------- Callbacks (these run on the BLE task: keep them tiny) ----------
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *server) {
    deviceConnected = true;
    Serial.println("Phone connected.");
  }
  void onDisconnect(BLEServer *server) {
    deviceConnected = false;
    restartAdvertising = true;                // loop() will restart advertising
    Serial.println("Phone disconnected.");
  }
};

class LampCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *characteristic) {
    // 'auto' works whether this board package returns String (3.x) or std::string (2.x)
    auto raw = characteristic->getValue();
    size_t len = raw.length();
    if (len == 0) return;

    int command = -1;
    uint8_t first = (uint8_t)raw[0];

    if (len == 1 && first <= 2) {
      command = first;                        // A raw byte: 0, 1 or 2
    } else {
      String text;                            // Otherwise treat it as text
      for (size_t i = 0; i < len; i++) text += (char)raw[i];
      text.trim();
      text.toUpperCase();
      if (text == "ON" || text == "1")        command = 1;
      else if (text == "OFF" || text == "0")  command = 0;
      else if (text == "TOGGLE")              command = 2;
    }

    pendingCommand = command;                 // Just record it. loop() acts on it.
  }
};

// ---------- Sensors ----------
void updateSensors() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    Serial.println("Sensor read failed.");
    return;
  }

  int16_t  t100 = (int16_t)lroundf(t * 100.0f);     // 0.01 degree units
  uint16_t h100 = (uint16_t)lroundf(h * 100.0f);    // 0.01 percent units

  // Hand over the raw bytes (the ESP32 is little-endian, as Bluetooth requires)
  pTemp->setValue((uint8_t *)&t100, 2);
  pHum->setValue((uint8_t *)&h100, 2);

  if (deviceConnected) {
    pTemp->notify();
    pHum->notify();
  }
  Serial.printf("Sensors: %.2f C, %.2f %%\n", t100 / 100.0, h100 / 100.0);
}

// ---------- Button: short press toggles, long press opens the pairing window ----------
void handleButton(unsigned long now) {
  static bool wasDown = false;
  static unsigned long downSince = 0;
  static bool longHandled = false;

  bool down = (digitalRead(buttonPin) == LOW);

  if (down && !wasDown) {
    wasDown = true;
    downSince = now;
    longHandled = false;
  } else if (down && wasDown && !longHandled && (now - downSince) >= longPressMs) {
    longHandled = true;
    if (PAIRING_WINDOW_MODE && !deviceConnected) {
      advertisingUntil = now + pairingWindowMs;
      if (!advertising) startAdvertising();
      Serial.println("Pairing window open for 60 seconds.");
    }
  } else if (!down && wasDown) {
    wasDown = false;
    unsigned long held = now - downSince;
    if (!longHandled && held >= debounceDelay) setLamp(!lampOn, "button");
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(lampPin, OUTPUT);
  digitalWrite(lampPin, LOW);
  pinMode(statusLed, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);
  dht.begin();

  BLEDevice::init(DEVICE_NAME);
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  // --- The Lamp service ---
  BLEService *lampService = pServer->createService(LAMP_SERVICE_UUID);
  pLamp = lampService->createCharacteristic(
      LAMP_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE |
      BLECharacteristic::PROPERTY_NOTIFY);
  pLamp->setCallbacks(new LampCallbacks());
  pLamp->addDescriptor(new BLE2902());        // Lets the phone switch notifications on
  uint8_t off = 0;
  pLamp->setValue(&off, 1);
  lampService->start();

  // --- The Environmental Sensing service (standard) ---
  BLEService *envService = pServer->createService(BLEUUID((uint16_t)ENV_SERVICE_UUID));
  pTemp = envService->createCharacteristic(
      BLEUUID((uint16_t)TEMP_CHAR_UUID),
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  pTemp->addDescriptor(new BLE2902());
  pHum = envService->createCharacteristic(
      BLEUUID((uint16_t)HUM_CHAR_UUID),
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  pHum->addDescriptor(new BLE2902());
  envService->start();

  // --- Advertising ---
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(LAMP_SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);    // Helps with iPhone connection issues
  adv->setMinPreferred(0x12);

  if (!PAIRING_WINDOW_MODE) {
    startAdvertising();
  } else {
    Serial.println("Hidden. Long-press the button to open a 60 second pairing window.");
  }

  updateSensors();
}

// ---------- Main loop ----------
void loop() {
  unsigned long now = millis();

  // 1. A command from the phone, recorded by the callback
  if (pendingCommand >= 0) {
    int command = pendingCommand;
    pendingCommand = -1;
    if (command == 0) setLamp(false, "bluetooth");
    else if (command == 1) setLamp(true, "bluetooth");
    else if (command == 2) setLamp(!lampOn, "bluetooth");
  }

  // 2. The physical button
  handleButton(now);

  // 3. After a disconnect, become visible again (if the security mode allows)
  if (restartAdvertising) {
    restartAdvertising = false;
    delay(300);                               // Give the Bluetooth stack a moment
    if (!PAIRING_WINDOW_MODE) startAdvertising();
    else advertising = false;                 // Hidden again until the next pairing window
  }

  // 4. Close the pairing window when its time is up
  if (PAIRING_WINDOW_MODE && advertising && !deviceConnected &&
      (long)(now - advertisingUntil) >= 0) {
    stopAdvertising();
  }

  // 5. Sensors
  if (now - lastSensor >= sensorInterval) {
    lastSensor = now;
    updateSensors();
  }

  // 6. Status LED: solid = connected, blinking = advertising, off = hidden
  if (deviceConnected) digitalWrite(statusLed, HIGH);
  else if (advertising) digitalWrite(statusLed, (now / 500) % 2);
  else digitalWrite(statusLed, LOW);
}
