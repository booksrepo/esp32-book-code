/*
  Project 19, Stage 1: Read Cards
  Prints the UID of each card or fob held to the MFRC522 reader.
*/

#include <SPI.h>
#include <MFRC522.h>

const int SS_PIN   = 5;
const int RST_PIN  = 22;
const int SCK_PIN  = 18;
const int MISO_PIN = 19;
const int MOSI_PIN = 23;

MFRC522 reader(SS_PIN, RST_PIN);

void setup() {
  Serial.begin(115200);
  delay(500);

  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, SS_PIN);
  reader.PCD_Init();
  delay(50);

  Serial.println("MFRC522 check:");
  reader.PCD_DumpVersionToSerial();   // Prints the reader's firmware version

  Serial.println("Hold a card or fob close to the reader...");
}

void loop() {
  if (!reader.PICC_IsNewCardPresent()) return;   // Nothing there
  if (!reader.PICC_ReadCardSerial()) return;     // Could not read it

  Serial.print("UID:");
  for (byte i = 0; i < reader.uid.size; i++) {
    Serial.printf(" %02X", reader.uid.uidByte[i]);
  }

  MFRC522::PICC_Type type = reader.PICC_GetType(reader.uid.sak);
  Serial.print("   Type: ");
  Serial.println(reader.PICC_GetTypeName(type));

  reader.PICC_HaltA();        // Tell the card to stop talking
  reader.PCD_StopCrypto1();   // Reset the reader's encryption state
  delay(500);
}
