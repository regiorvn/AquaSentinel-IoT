/*
 * Flood Detector & Rain Sensor — Arduino Nano Receiver Node (CC1101 433MHz)
 *
 * Byte-for-byte RF compatible with pico_transmitter/cc1101.py (433.92 MHz, GFSK, 38.4 kbps).
 * Zero external libraries required (uses built-in SPI.h only).
 * Prints single-line JSON over USB Serial (115200 baud) for flask_server/app.py.
 *
 * Wiring (Arduino Nano -> CC1101):
 *   GND  -> Pin 1 (GND)
 *   3V3  -> Pin 2 (VCC)   ** STRICTLY 3.3V — NEVER 5V! **
 *   D2   -> Pin 3 (GDO0)
 *   D10  -> Pin 4 (CSN)   [use level shifter or 1k/2k voltage divider]
 *   D13  -> Pin 5 (SCK)   [use level shifter or 1k/2k voltage divider]
 *   D11  -> Pin 6 (MOSI)  [use level shifter or 1k/2k voltage divider]
 *   D12  -> Pin 7 (MISO/GDO1)
 *   D3   -> Pin 8 (GDO2)  [optional]
 */

#include <SPI.h>

// --- Pin Definitions ---
const uint8_t PIN_CSN  = 10;
const uint8_t PIN_MISO = 12;

// --- CC1101 Strobes & Registers ---
const uint8_t CC_SRES      = 0x30;
const uint8_t CC_SRX       = 0x34;
const uint8_t CC_SIDLE     = 0x36;
const uint8_t CC_SFRX      = 0x3A;
const uint8_t CC_SFTX      = 0x3B;

const uint8_t CC_PARTNUM   = 0x30;
const uint8_t CC_VERSION   = 0x31;
const uint8_t CC_MARCSTATE = 0x35;
const uint8_t CC_RXBYTES   = 0x3B;
const uint8_t CC_PATABLE   = 0x3E;
const uint8_t CC_RXFIFO    = 0x3F;

const uint8_t CC_WRITE_BURST = 0x40;
const uint8_t CC_READ_SINGLE = 0x80;
const uint8_t CC_READ_BURST  = 0xC0;

// Exact register table matching pico_transmitter/cc1101.py (433.92 MHz, 26 MHz XTAL)
const uint8_t CONFIG_433MHZ[][2] = {
  {0x00, 0x29}, // IOCFG2
  {0x02, 0x06}, // IOCFG0
  {0x03, 0x47}, // FIFOTHR
  {0x06, 0x3D}, // PKTLEN (max 61 bytes)
  {0x07, 0x04}, // PKTCTRL1 (append RSSI/LQI, no addr check)
  {0x08, 0x05}, // PKTCTRL0 (variable length, CRC enabled)
  {0x09, 0x00}, // ADDR
  {0x0A, 0x00}, // CHANNR
  {0x0B, 0x06}, // FSCTRL1
  {0x0C, 0x00}, // FSCTRL0
  {0x0D, 0x10}, // FREQ2 (433.92 MHz)
  {0x0E, 0xB0}, // FREQ1
  {0x0F, 0x71}, // FREQ0
  {0x10, 0xCA}, // MDMCFG4
  {0x11, 0x83}, // MDMCFG3
  {0x12, 0x13}, // MDMCFG2
  {0x13, 0x22}, // MDMCFG1
  {0x14, 0xF8}, // MDMCFG0
  {0x15, 0x35}, // DEVIATN
  {0x18, 0x18}, // MCSM0
  {0x19, 0x16}, // FOCCFG
  {0x1B, 0x43}, // AGCCTRL2
  {0x20, 0xFB}, // WORCTRL
  {0x23, 0xE9}, // FSCAL3
  {0x24, 0x2A}, // FSCAL2
  {0x25, 0x00}, // FSCAL1
  {0x26, 0x1F}, // FSCAL0
  {0x2C, 0x81}, // TEST2
  {0x2D, 0x35}, // TEST1
  {0x2E, 0x09}, // TEST0
};

const SPISettings CC_SPI(2000000, MSBFIRST, SPI_MODE0);

bool radioReady = false;
unsigned long lastRetryMs = 0;

// ---------------------------------------------------------------------------
// Low-level CC1101 SPI helpers
// ---------------------------------------------------------------------------
void ccSelect() {
  SPI.beginTransaction(CC_SPI);
  digitalWrite(PIN_CSN, LOW);
  unsigned long t0 = millis();
  while (digitalRead(PIN_MISO) == HIGH) {
    if (millis() - t0 > 50) break;
  }
}

void ccDeselect() {
  digitalWrite(PIN_CSN, HIGH);
  SPI.endTransaction();
}

uint8_t ccStrobe(uint8_t cmd) {
  ccSelect();
  uint8_t resp = SPI.transfer(cmd);
  ccDeselect();
  return resp;
}

void ccWriteReg(uint8_t addr, uint8_t val) {
  ccSelect();
  SPI.transfer(addr);
  SPI.transfer(val);
  ccDeselect();
}

void ccWriteBurst(uint8_t addr, const uint8_t *data, uint8_t len) {
  ccSelect();
  SPI.transfer(addr | CC_WRITE_BURST);
  for (uint8_t i = 0; i < len; i++) {
    SPI.transfer(data[i]);
  }
  ccDeselect();
}

uint8_t ccReadReg(uint8_t addr) {
  ccSelect();
  SPI.transfer(addr | CC_READ_SINGLE);
  uint8_t val = SPI.transfer(0x00);
  ccDeselect();
  return val;
}

uint8_t ccReadStatus(uint8_t addr) {
  ccSelect();
  SPI.transfer(addr | CC_READ_BURST);
  uint8_t val = SPI.transfer(0x00);
  ccDeselect();
  return val;
}

void ccReadBurst(uint8_t addr, uint8_t *buf, uint8_t len) {
  ccSelect();
  SPI.transfer(addr | CC_READ_BURST);
  for (uint8_t i = 0; i < len; i++) {
    buf[i] = SPI.transfer(0x00);
  }
  ccDeselect();
}

void ccReset() {
  digitalWrite(PIN_CSN, HIGH);
  delayMicroseconds(30);
  digitalWrite(PIN_CSN, LOW);
  delayMicroseconds(30);
  digitalWrite(PIN_CSN, HIGH);
  delayMicroseconds(45);
  ccStrobe(CC_SRES);
  delay(5);
}

void ccStartReceive() {
  ccStrobe(CC_SIDLE);
  ccStrobe(CC_SFRX);
  ccStrobe(CC_SRX);
}

bool ccInit433MHz(uint8_t &partnum, uint8_t &version) {
  ccReset();
  partnum = ccReadStatus(CC_PARTNUM);
  version = ccReadStatus(CC_VERSION);

  if (version == 0x00 || version == 0xFF) {
    return false;
  }

  ccStrobe(CC_SIDLE);
  const size_t count = sizeof(CONFIG_433MHZ) / sizeof(CONFIG_433MHZ[0]);
  for (size_t i = 0; i < count; i++) {
    ccWriteReg(CONFIG_433MHZ[i][0], CONFIG_433MHZ[i][1]);
  }
  const uint8_t paTable[8] = {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  ccWriteBurst(CC_PATABLE, paTable, 8);

  ccStrobe(CC_SFRX);
  ccStrobe(CC_SFTX);
  ccStartReceive();
  return true;
}

float rssiToDbm(uint8_t raw) {
  if (raw >= 128) {
    return ((int)raw - 256) / 2.0f - 74.0f;
  }
  return raw / 2.0f - 74.0f;
}

// ---------------------------------------------------------------------------
// Parse transmitter CSV: NODE,SEQ,DIST_CM,WATER_CM,RAIN_DIG,STATUS
// and emit JSON for flask_server/app.py
// ---------------------------------------------------------------------------
void emitJsonFromCsv(char *csv, float rssiDbm) {
  char *fields[6];
  uint8_t idx = 0;
  char *tok = strtok(csv, ",");
  while (tok != NULL && idx < 6) {
    fields[idx++] = tok;
    tok = strtok(NULL, ",");
  }
  if (idx != 6) return;

  const char *nodeId = fields[0];
  long seq = atol(fields[1]);
  float distVal = atof(fields[2]);
  float waterVal = atof(fields[3]);
  int rainDig = atoi(fields[4]);
  const char *status = fields[5];

  Serial.print(F("{\"node\":\""));
  Serial.print(nodeId);
  Serial.print(F("\",\"seq\":"));
  Serial.print(seq);
  Serial.print(F(",\"distance_cm\":"));
  if (distVal < 0) Serial.print(F("null"));
  else Serial.print(distVal, 1);
  Serial.print(F(",\"water_level_cm\":"));
  if (waterVal < 0) Serial.print(F("null"));
  else Serial.print(waterVal, 1);
  Serial.print(F(",\"is_raining\":"));
  Serial.print(rainDig ? F("true") : F("false"));
  Serial.print(F(",\"status\":\""));
  Serial.print(status);
  Serial.print(F("\",\"rssi_dbm\":"));
  Serial.print(rssiDbm, 1);
  Serial.println(F("}"));
}

void tryInitRadio() {
  uint8_t part = 0, ver = 0;
  if (ccInit433MHz(part, ver)) {
    radioReady = true;
    Serial.print(F("{\"event\":\"receiver_ready\",\"board\":\"arduino_nano\",\"ok\":true,\"partnum\":"));
    Serial.print(part);
    Serial.print(F(",\"version\":"));
    Serial.print(ver);
    Serial.println(F("}"));
  } else {
    radioReady = false;
    Serial.print(F("{\"event\":\"receiver_error\",\"board\":\"arduino_nano\",\"ok\":false,\"partnum\":"));
    Serial.print(part);
    Serial.print(F(",\"version\":"));
    Serial.print(ver);
    Serial.println(F(",\"hint\":\"CC1101 not detected - check 3.3V VCC, GND, CSN=D10, MOSI=D11, MISO=D12, SCK=D13, GDO0=D2\"}"));
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_CSN, OUTPUT);
  digitalWrite(PIN_CSN, HIGH);
  SPI.begin();

  delay(200);
  tryInitRadio();
  lastRetryMs = millis();
}

void loop() {
  if (!radioReady) {
    if (millis() - lastRetryMs >= 3000) {
      lastRetryMs = millis();
      tryInitRadio();
    }
    delay(20);
    return;
  }

  uint8_t rxBytesReg = ccReadStatus(CC_RXBYTES);
  uint8_t marcState = ccReadStatus(CC_MARCSTATE) & 0x1F;

  // Handle RX FIFO overflow
  if ((rxBytesReg & 0x80) || marcState == 0x11) {
    ccStartReceive();
    delay(10);
    return;
  }

  uint8_t numBytes = rxBytesReg & 0x7F;
  if (numBytes < 3) {
    if (marcState == 0x01) { // IDLE -> re-enter RX
      ccStrobe(CC_SRX);
    }
    delay(10);
    return;
  }

  uint8_t pktLen = ccReadReg(CC_RXFIFO);
  if (pktLen == 0 || pktLen > 61) {
    ccStartReceive();
    return;
  }

  unsigned long t0 = millis();
  while ((ccReadStatus(CC_RXBYTES) & 0x7F) < (pktLen + 2)) {
    if (millis() - t0 > 100) {
      ccStartReceive();
      return;
    }
  }

  uint8_t payload[62];
  uint8_t statusBytes[2];
  ccReadBurst(CC_RXFIFO, payload, pktLen);
  ccReadBurst(CC_RXFIFO, statusBytes, 2);
  payload[pktLen] = '\0';

  float rssiDbm = rssiToDbm(statusBytes[0]);
  bool crcOk = (statusBytes[1] & 0x80) != 0;

  ccStartReceive();

  if (!crcOk) {
    Serial.print(F("{\"event\":\"crc_error\",\"rssi_dbm\":"));
    Serial.print(rssiDbm, 1);
    Serial.println(F("}"));
    return;
  }

  emitJsonFromCsv((char *)payload, rssiDbm);
}
