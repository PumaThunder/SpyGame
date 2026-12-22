// PN532 NFC reader, polled from a FreeRTOS task so the UI never stutters.
//
// This talks to the PN532 with its own software ("bit-banged") I2C instead of
// the ESP32's I2C hardware. The PN532 holds the clock line low for long
// stretches while it works (clock stretching), especially while a card is in
// range. The ESP32-S3 I2C hardware gives up on that, then locks up with
// ESP_ERR_INVALID_STATE and can't recover. Software I2C simply waits for the
// PN532, however long it takes, so it can't get stuck that way.
#include <Arduino.h>
#include <driver/gpio.h>
#include "config.h"
#include "hw.h"

static QueueHandle_t cardQueue = nullptr;
static volatile bool readerOk = false;

struct CardEvent {
  uint8_t uid[7];
  uint8_t len;
};

static int curSda = NFC_SDA, curScl = NFC_SCL;

// Try the configured pins first, then every other pairing of the spare
// header pins, so the reader works whichever way round it is wired.
// Each entry: {mode, pinA, pinB}. Mode 0 = I2C (A = SDA, B = SCL).
// Mode 1 = HSU serial (A = ESP32 RX <- PN532 TX/SDA pin, B = ESP32 TX -> PN532 RX/SCL pin).
static const int8_t PIN_TRIES[][3] = {
  {0, NFC_SDA, NFC_SCL}, {0, 2, 1}, {0, 1, 2},  // I2C first: the usual setting
  {1, 2, 1}, {1, 1, 2}, {0, 1, 40}, {0, 40, 1}, {0, 2, 40}, {0, 40, 2},
  {1, 40, 1}, {1, 1, 40}, {1, 40, 2}, {1, 2, 40},
};
static uint8_t tryIdx = 0;
static int goodMode = -1, goodSda = -1, goodScl = -1;  // how the reader was last found

// ------------------------------------------------------- software I2C ----
#define PN532_ADDR 0x24
#define I2C_HALF_US 6           // ~70 kHz
#define I2C_STRETCH_MS 250      // longest we wait for the PN532 to let go of SCL

static gpio_num_t pSda, pScl;

static inline void sda_hi() { gpio_set_level(pSda, 1); }
static inline void sda_lo() { gpio_set_level(pSda, 0); }
static inline void scl_lo() { gpio_set_level(pScl, 0); }
static inline int sda_rd() { return gpio_get_level(pSda); }

static bool scl_hi() {  // release SCL and wait while the PN532 stretches it
  gpio_set_level(pScl, 1);
  uint32_t t0 = micros();
  while (!gpio_get_level(pScl)) {
    if (micros() - t0 > I2C_STRETCH_MS * 1000UL) return false;
    if (micros() - t0 > 200) vTaskDelay(1);
  }
  return true;
}

static void i2c_setup(int sda, int scl) {
  pSda = (gpio_num_t)sda;
  pScl = (gpio_num_t)scl;
  gpio_config_t c = {};
  c.pin_bit_mask = (1ULL << sda) | (1ULL << scl);
  c.mode = GPIO_MODE_INPUT_OUTPUT_OD;
  c.pull_up_en = GPIO_PULLUP_ENABLE;
  gpio_config(&c);
  sda_hi();
  gpio_set_level(pScl, 1);
  delayMicroseconds(50);
  // Free a bus left half-way through a byte: clock until SDA is released
  for (int i = 0; i < 16 && !sda_rd(); i++) {
    scl_lo();
    delayMicroseconds(I2C_HALF_US);
    scl_hi();
    delayMicroseconds(I2C_HALF_US);
  }
}

static bool i2c_start() {
  sda_hi();
  if (!scl_hi()) return false;
  delayMicroseconds(I2C_HALF_US);
  sda_lo();
  delayMicroseconds(I2C_HALF_US);
  scl_lo();
  return true;
}

static void i2c_stop() {
  sda_lo();
  delayMicroseconds(I2C_HALF_US);
  scl_hi();
  delayMicroseconds(I2C_HALF_US);
  sda_hi();
  delayMicroseconds(I2C_HALF_US);
}

static bool i2c_write(uint8_t b) {  // true = ACK
  for (int i = 7; i >= 0; i--) {
    if (b & (1 << i)) sda_hi();
    else sda_lo();
    delayMicroseconds(I2C_HALF_US);
    if (!scl_hi()) return false;
    delayMicroseconds(I2C_HALF_US);
    scl_lo();
  }
  sda_hi();
  delayMicroseconds(I2C_HALF_US);
  if (!scl_hi()) return false;
  bool ack = !sda_rd();
  delayMicroseconds(I2C_HALF_US);
  scl_lo();
  return ack;
}

static bool i2c_read(uint8_t *out, bool ack) {
  uint8_t b = 0;
  sda_hi();
  for (int i = 0; i < 8; i++) {
    delayMicroseconds(I2C_HALF_US);
    if (!scl_hi()) return false;
    b = (b << 1) | (sda_rd() ? 1 : 0);
    delayMicroseconds(I2C_HALF_US);
    scl_lo();
  }
  if (ack) sda_lo();
  else sda_hi();
  delayMicroseconds(I2C_HALF_US);
  if (!scl_hi()) return false;
  delayMicroseconds(I2C_HALF_US);
  scl_lo();
  sda_hi();
  *out = b;
  return true;
}

// Read n bytes (the first one is the PN532's ready/status byte)
static bool pn_read(uint8_t *buf, int n) {
  if (!i2c_start()) return false;
  if (!i2c_write((PN532_ADDR << 1) | 1)) {
    i2c_stop();
    return false;
  }
  for (int i = 0; i < n; i++) {
    if (!i2c_read(&buf[i], i < n - 1)) {
      i2c_stop();
      return false;
    }
  }
  i2c_stop();
  return true;
}

static bool pn_write(const uint8_t *buf, int n) {
  if (!i2c_start()) return false;
  bool ok = i2c_write(PN532_ADDR << 1);
  for (int i = 0; ok && i < n; i++) ok = i2c_write(buf[i]);
  i2c_stop();
  return ok;
}

static bool pn_wait_ready(uint32_t ms) {
  uint32_t t0 = millis();
  uint8_t st;
  do {
    if (pn_read(&st, 1) && (st & 0x01)) return true;
    vTaskDelay(pdMS_TO_TICKS(3));
  } while (millis() - t0 < ms);
  return false;
}

// ----------------------------------------------------- PN532 commands ----
static bool useHsu = false;
static bool useHsuDebug = true;  // log what comes back while hunting for the reader  // true = PN532 in HSU (serial) mode, false = I2C

static int build_frame(const uint8_t *cmd, int n, uint8_t *f) {
  int len = n + 1;  // + TFI
  int k = 0;
  f[k++] = 0x00;
  f[k++] = 0x00;
  f[k++] = 0xFF;
  f[k++] = len;
  f[k++] = (uint8_t)(~len + 1);
  f[k++] = 0xD4;
  uint8_t sum = 0xD4;
  for (int i = 0; i < n; i++) {
    f[k++] = cmd[i];
    sum += cmd[i];
  }
  f[k++] = (uint8_t)(~sum + 1);
  f[k++] = 0x00;
  return k;
}

static bool pn_send(const uint8_t *cmd, int n) {
  uint8_t f[40];
  int k = build_frame(cmd, n, f);
  return pn_write(f, k);
}

static const uint8_t ACK_FRAME[] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};

static void pn_abort() {  // tell the PN532 to drop the command it's working on
  if (useHsu) Serial1.write(ACK_FRAME, sizeof(ACK_FRAME));
  else pn_write(ACK_FRAME, sizeof(ACK_FRAME));
  vTaskDelay(pdMS_TO_TICKS(5));
}

// ------------------------------------------------ HSU (serial) mode ----
// With both switches on the PN532 set to OFF it talks serial at 115200 baud
// over the same two wires (its SDA pin becomes TX, SCL becomes RX). Serial
// has no clock stretching at all, so it's the most reliable way to talk to it.
static bool hsu_read(uint8_t *buf, int n, uint32_t ms) {
  uint32_t t0 = millis();
  int got = 0;
  while (got < n) {
    if (Serial1.available()) buf[got++] = Serial1.read();
    else if (millis() - t0 > ms) return false;
    else vTaskDelay(1);
  }
  return true;
}

static void hsu_setup(int rx, int tx) {
  Serial1.end();
  Serial1.begin(115200, SERIAL_8N1, rx, tx);
  vTaskDelay(pdMS_TO_TICKS(10));
  // Wake-up: a long preamble brings it out of low-power mode
  static const uint8_t WAKE[] = {0x55, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  Serial1.write(WAKE, sizeof(WAKE));
  Serial1.flush();
  vTaskDelay(pdMS_TO_TICKS(20));
  while (Serial1.available()) Serial1.read();
}

static const char *lastFail = "";

// Same reply layout as the I2C version: r[6] = 0xD5, r[7] = command + 1, data from r[8]
static int hsu_command(const uint8_t *cmd, int n, uint8_t *r, int rn, uint32_t timeout) {
  while (Serial1.available()) Serial1.read();
  uint8_t f[40];
  int k = build_frame(cmd, n, f);
  Serial1.write(f, k);
  Serial1.flush();
  // Look for the ACK (00 FF 00 FF 00) anywhere in what comes back, so a stray
  // byte at the start doesn't throw us off. Keep what we saw for the log.
  static uint8_t seen[16];
  int nseen = 0, match = 0;
  static const uint8_t ACK_TAIL[] = {0x00, 0xFF, 0x00, 0xFF, 0x00};
  uint32_t ta = millis();
  while (match < 5) {
    uint8_t c;
    if (!hsu_read(&c, 1, 5)) {
      if (millis() - ta > 100) {
        if (useHsuDebug) {
          Serial.printf("[nfc] serial: got %d bytes instead of an ACK:", nseen);
          for (int i = 0; i < nseen; i++) Serial.printf(" %02X", seen[i]);
          Serial.println();
        }
        lastFail = nseen ? "garbled acknowledgement" : "no acknowledgement";
        return -1;
      }
      continue;
    }
    if (nseen < (int)sizeof(seen)) seen[nseen++] = c;
    if (c == ACK_TAIL[match]) match++;
    else match = (c == 0x00) ? 1 : 0;
  }
  // Wait for the reply's start code 00 FF
  uint32_t t0 = millis();
  uint8_t prev = 0xAA, c;
  for (;;) {
    if (!hsu_read(&c, 1, 10)) {
      if (millis() - t0 > timeout) {
        pn_abort();
        return 0;
      }
      continue;
    }
    if (prev == 0x00 && c == 0xFF) break;
    prev = c;
  }
  uint8_t lh[2];
  if (!hsu_read(lh, 2, 20) || (uint8_t)(lh[0] + lh[1]) != 0) return 0;
  int len = lh[0];
  memset(r, 0, rn);
  r[0] = 0x01;
  r[3] = 0xFF;
  r[4] = lh[0];
  r[5] = lh[1];
  uint8_t tmp[64];
  if (len > (int)sizeof(tmp) || !hsu_read(tmp, len + 2, 50)) {  // + checksum + postamble
    lastFail = "reply read failed";
    return -1;
  }
  int copy = len < rn - 6 ? len : rn - 6;
  memcpy(r + 6, tmp, copy);
  if (r[6] != 0xD5 || r[7] != cmd[0] + 1) return 0;
  return 1;
}

// Send a command and read its reply into r[] (r[0] = status byte,
// r[6] = 0xD5, r[7] = command + 1, data from r[8]).
// Returns 1 = ok, 0 = no reply in time, -1 = no ACK (reader not answering).
static int pn_command(const uint8_t *cmd, int n, uint8_t *r, int rn, uint32_t timeout) {
  if (useHsu) return hsu_command(cmd, n, r, rn, timeout);
  if (!pn_send(cmd, n)) {
    vTaskDelay(pdMS_TO_TICKS(5));  // it may have been asleep or busy: try once more
    if (!pn_send(cmd, n)) {
      lastFail = "command not accepted";
      return -1;
    }
  }
  if (!pn_wait_ready(100)) {
    lastFail = "no acknowledgement";
    return -1;
  }
  uint8_t ack[7];
  if (!pn_read(ack, 7) || ack[1] != 0x00 || ack[2] != 0x00 || ack[3] != 0xFF || ack[4] != 0x00 ||
      ack[5] != 0xFF) {
    lastFail = "garbled acknowledgement";
    return -1;
  }
  if (!pn_wait_ready(timeout)) {
    pn_abort();
    return 0;
  }
  if (!pn_read(r, rn)) {
    lastFail = "reply read failed";
    return -1;
  }
  if (r[6] != 0xD5 || r[7] != cmd[0] + 1) return 0;
  return 1;
}

static void connect_bus(int mode, int a, int b) {
  useHsu = mode == 1;
  curSda = a;
  curScl = b;
  if (useHsu) {
    hsu_setup(a, b);
  } else {
    Serial1.end();
    i2c_setup(a, b);
    pn_abort();  // also wakes it up
  }
}

static bool configure_reader() {
  uint8_t r[16];
  static const uint8_t SAM[] = {0x14, 0x01, 0x14, 0x01};          // normal mode
  static const uint8_t RETRIES[] = {0x32, 0x05, 0xFF, 0x01, 0x01};  // answer quickly if no card
  static const uint8_t GET_FW[] = {0x02};
  if (useHsu) pn_command(SAM, sizeof(SAM), r, 10, 100);  // serial mode must hear this first
  if (useHsu) {  // wake it once more in case the first one was missed
    static const uint8_t WAKE2[] = {0x55, 0x55, 0x00, 0x00, 0x00};
    Serial1.write(WAKE2, sizeof(WAKE2));
    Serial1.flush();
    vTaskDelay(pdMS_TO_TICKS(10));
    pn_command(SAM, sizeof(SAM), r, 10, 100);
  }
  if (pn_command(GET_FW, 1, r, 14, 100) != 1) return false;
  static uint8_t fw[3];
  memcpy(fw, &r[8], 3);
  if (pn_command(SAM, sizeof(SAM), r, 10, 100) != 1) Serial.println("[nfc] SAMConfig failed");
  if (pn_command(RETRIES, sizeof(RETRIES), r, 10, 100) != 1) Serial.println("[nfc] RFConfig failed");
  Serial.printf("[nfc] PN5%02X firmware %d.%d, %s on GPIO%d/GPIO%d\n", fw[0], fw[1], fw[2],
                useHsu ? "serial (HSU) mode" : "I2C mode (software)", curSda, curScl);
  return true;
}

static bool start_reader() {
  int mode, a, b;
  if (goodMode >= 0) {  // it worked before: keep using the same settings
    mode = goodMode;
    a = goodSda;
    b = goodScl;
  } else {
    const int8_t *p = PIN_TRIES[tryIdx];
    tryIdx = (tryIdx + 1) % (sizeof(PIN_TRIES) / sizeof(PIN_TRIES[0]));
    mode = p[0];
    a = p[1];
    b = p[2];
  }
  connect_bus(mode, a, b);
  if (!configure_reader()) return false;
  goodMode = mode;
  goodSda = a;
  goodScl = b;
  useHsuDebug = false;
  return true;
}

// Look for one ISO14443A card (NTAG / MIFARE).
// Returns 1 = card found, 0 = no card, -1 = no answer from the reader.
static int read_card(uint8_t *uid, uint8_t *len) {
  static const uint8_t INLIST[] = {0x4A, 0x01, 0x00};
  uint8_t b[32];
  int r = pn_command(INLIST, sizeof(INLIST), b, sizeof(b), 300);
  if (r < 0) {
    Serial.printf("[nfc] card search failed: %s\n", lastFail);
    return -1;
  }
  if (r == 0) return 0;
  // b[8] NbTg, b[9] Tg, b[10..11] SENS_RES, b[12] SEL_RES, b[13] UID length, b[14..] UID
  if (b[8] < 1) return 0;
  uint8_t n = b[13];
  if (n == 0 || n > 10) return 0;
  if (n > 7) n = 7;
  memcpy(uid, &b[14], n);
  *len = n;
  // Let go of the card, so the reader is back in a clean state for the next one
  static const uint8_t RELEASE[] = {0x52, 0x00};
  uint8_t rr[10];
  pn_command(RELEASE, sizeof(RELEASE), rr, sizeof(rr), 50);
  return 1;
}

// Quick restart on the same pins, without telling the game the reader is gone
static bool soft_restart() {
  connect_bus(useHsu ? 1 : 0, curSda, curScl);
  return configure_reader();
}

static void nfc_task(void *) {
  uint8_t lastUid[7] = {0};
  uint8_t lastLen = 0;
  uint32_t lastSeen = 0;
  uint32_t lastRetry = 0;
  int errors = 0;

  for (;;) {
    if (!readerOk) {
      if (millis() - lastRetry > 1500) {
        lastRetry = millis();
        readerOk = start_reader();
        if (!readerOk)
          Serial.printf("[nfc] no PN532 (%s, GPIO%d/GPIO%d) - trying next\n", useHsu ? "serial" : "I2C", curSda,
                        curScl);
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    uint8_t uid[7] = {0};
    uint8_t len = 0;
    int r = read_card(uid, &len);
    if (r < 0) {  // a hiccup: quietly restart the reader and carry on
      bool back = soft_restart();
      Serial.printf("[nfc] restart %s\n", back ? "ok" : "failed");
      if (back) {
        errors = 0;
      } else if (++errors >= 15) {  // several seconds with no reader: report it
        Serial.println("[nfc] reader lost - it has stopped answering completely");
        readerOk = false;
        errors = 0;
      }
      vTaskDelay(pdMS_TO_TICKS(150));
      continue;
    }
    errors = 0;
    bool found = r > 0;
    if (found && len > 0) {
      if (len > 7) len = 7;
      bool same = (len == lastLen && memcmp(uid, lastUid, len) == 0);
      // A card resting on the reader only counts once. Lift it off for a
      // moment (1.5 s) and it counts as a new tap.
      if (!same || millis() - lastSeen > 1500) {
        CardEvent ev;
        memcpy(ev.uid, uid, 7);
        ev.len = len;
        xQueueSend(cardQueue, &ev, 0);
        Serial.print("[nfc] card ");
        for (int i = 0; i < len; i++) Serial.printf("%02X", uid[i]);
        Serial.println();
      }
      memcpy(lastUid, uid, 7);
      lastLen = len;
      lastSeen = millis();
    }
    vTaskDelay(pdMS_TO_TICKS(120));
  }
}

void nfc_init() {
#if SIMULATE_NFC
  Serial.println("[nfc] SIMULATE_NFC=1 - reader disabled, use the on-screen agent picker");
  return;
#endif
  cardQueue = xQueueCreate(4, sizeof(CardEvent));
  xTaskCreatePinnedToCore(nfc_task, "nfc", 4096, nullptr, 1, nullptr, 0);
}

bool nfc_ok() { return SIMULATE_NFC || readerOk; }

bool nfc_get_card(uint8_t *uid, uint8_t *len) {
  if (!cardQueue) return false;
  CardEvent ev;
  if (xQueueReceive(cardQueue, &ev, 0) != pdTRUE) return false;
  memcpy(uid, ev.uid, 7);
  *len = ev.len;
  return true;
}

// e.g. "SDA 1 / SCL 2", for the game master console.
const char *nfc_pins() {
  static char buf[24];
  if (SIMULATE_NFC) return "test mode";
  if (!readerOk) return "searching";
  snprintf(buf, sizeof(buf), "%s %d/%d", useHsu ? "SERIAL" : "I2C", curSda, curScl);
  return buf;
}
