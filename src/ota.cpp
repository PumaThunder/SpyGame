#include "ota.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include <esp_heap_caps.h>
#include <WiFi.h>
#include "config.h"
#include "game.h"
#include "version.h"

extern const uint8_t CA_BUNDLE[];
extern const size_t CA_BUNDLE_LEN;

static volatile OtaState state = OTA_IDLE;
static volatile int progress = 0;
static char newVer[24] = "";
static char msg[120] = "Not checked yet";
static bool started = false;
static uint32_t connectedAt = 0;

OtaState ota_state() { return state; }
int ota_progress() { return progress; }
const char *ota_new_version() { return newVer; }
const char *ota_message() { return msg; }

// "v1.2.3" -> 1002003 (each part up to 999)
static long ver_num(const char *s) {
  while (*s && (*s < '0' || *s > '9')) s++;
  long v = 0;
  for (int part = 0; part < 3; part++) {
    long n = 0;
    while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
    v = v * 1000 + (n > 999 ? 999 : n);
    if (*s == '.') s++;
  }
  return v;
}

// Value of "key":"..." after position from, or "" if missing
static String json_str(const String &j, const char *key, int from = 0) {
  String k = String("\"") + key + "\":\"";
  int a = j.indexOf(k, from);
  if (a < 0) return "";
  a += k.length();
  int b = j.indexOf('"', a);
  return b < 0 ? "" : j.substring(a, b);
}

static void fail(const char *why) {
  snprintf(msg, sizeof(msg), "%s", why);
  Serial.printf("[ota] %s\n", why);
  state = OTA_FAILED;
}

static String binUrl;  // firmware.bin of a newer release found by a check

// mode 0: power-on (check, install unless a game is running)
// mode 1: check only (game master console)   mode 2: install what mode 1 found
static void ota_task(void *arg) {
  int mode = (int)(intptr_t)arg;
  NetworkClientSecure *client = new NetworkClientSecure;
  client->setCACertBundle(CA_BUNDLE, CA_BUNDLE_LEN);
  HTTPClient http;
  http.setUserAgent("SpyGame-ESP32");
  http.setTimeout(15000);
  http.setReuse(false);
  // Redirects are followed by hand below: HTTPClient keeps the old connection
  // when a redirect goes to another server, so the download would be asked
  // of github.com instead of GitHub's file server.
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  String bin;
  int code = 0;
  if (mode == 2) {
    bin = binUrl;
  } else {
  // 1. What's the latest release?
  String url = String("https://api.github.com/repos/") + UPDATE_REPO + "/releases/latest";
  if (!http.begin(*client, url)) {
    fail("Couldn't reach GitHub");
    goto done;
  }
  http.addHeader("Accept", "application/vnd.github+json");
    code = http.GET();
    Serial.printf("[ota] release check -> %d (free internal %u)\n", code,
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    if (code < 0) {
      char e[64] = "";
      client->lastError(e, sizeof(e));
      http.end();
      char b[120];
      snprintf(b, sizeof(b), "Couldn't reach GitHub (%d: %.60s)", code, e[0] ? e : "no detail");
      fail(b);
      goto done;
    }
    if (code == 404) {
      http.end();
      snprintf(msg, sizeof(msg), "No releases on GitHub yet");
      state = OTA_UP_TO_DATE;
      goto done;
    }
    if (code != 200) {
      http.end();
      char b[48];
      snprintf(b, sizeof(b), "GitHub check failed (%d)", code);
      fail(b);
      goto done;
    }
    String body = http.getString();
    http.end();
    String tag = json_str(body, "tag_name");
    for (int p = body.indexOf("\"browser_download_url\""); p >= 0; p = body.indexOf("\"browser_download_url\"", p + 1)) {
      String u = json_str(body, "browser_download_url", p);
      if (u.endsWith("/firmware.bin")) {
        bin = u;
        break;
      }
    }
    snprintf(newVer, sizeof(newVer), "%s", tag.c_str());
    Serial.printf("[ota] running %s, latest release %s\n", FIRMWARE_VERSION, tag.c_str());
    if (!tag.length() || ver_num(tag.c_str()) <= ver_num(FIRMWARE_VERSION)) {
      snprintf(msg, sizeof(msg), "Up to date");
      state = OTA_UP_TO_DATE;
      goto done;
    }
    if (!bin.length()) {
      fail("Release has no firmware.bin");
      goto done;
    }
    if (mode == 1 || G.phase == PHASE_RUNNING) {  // wait for the game master to say go
      binUrl = bin;
      snprintf(msg, sizeof(msg), "%s is ready to install", tag.c_str());
      state = OTA_AVAILABLE;
      goto done;
    }
  }
  {
    // 2. Download it straight into the spare app slot
    state = OTA_DOWNLOADING;
    progress = 0;
    String at = bin;
    int total = 0;
    char tlsErr[64] = "";
    for (int hop = 0, tries = 0; hop < 5;) {  // github.com -> GitHub's file server
      // A fresh secure client every time: once a NetworkClientSecure has been
      // stopped (http.end() does that) it forgets the certificate bundle, and
      // the next connection fails with -1.
      delete client;
      client = new NetworkClientSecure;
      client->setCACertBundle(CA_BUNDLE, CA_BUNDLE_LEN);
      if (!http.begin(*client, at)) {
        fail("Couldn't start the download");
        goto done;
      }
      code = http.GET();
      Serial.printf("[ota] GET %.50s... -> %d (free internal %u, PSRAM %u)\n", at.c_str(), code,
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
      if (code < 0) {
        client->lastError(tlsErr, sizeof(tlsErr));
        Serial.printf("[ota]   connection error: %s\n", tlsErr);
        http.end();
        if (++tries < 3) {
          delay(2000);
          continue;  // try the same address again
        }
        break;
      }
      if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
        at = http.getLocation();
        http.end();
        hop++;
        tries = 0;
        if (!at.length()) break;
        continue;
      }
      break;
    }
    total = code == 200 ? http.getSize() : 0;
    if (code != 200 || total <= 0) {
      http.end();
      char b[120];
      const char *host = at.indexOf("github.com/") > 0 ? "GitHub" : "file server";
      if (code < 0)
        snprintf(b, sizeof(b), "Couldn't connect to the %s (%d: %.50s)", host, code, tlsErr[0] ? tlsErr : "no detail");
      else
        snprintf(b, sizeof(b), "Download failed (%d, size %d)", code, total);
      fail(b);
      goto done;
    }
    if (!Update.begin(total)) {
      http.end();
      Serial.printf("[ota] Update.begin: %s\n", Update.errorString());
      fail("Not enough room for the update");
      goto done;
    }
    NetworkClient *s = http.getStreamPtr();
    static uint8_t buf[4096];
    int got = 0;
    uint32_t lastData = millis();
    while (got < total && millis() - lastData < 20000) {
      int avail = s->available();
      if (avail <= 0) {
        if (!http.connected()) break;
        delay(5);
        continue;
      }
      int n = s->readBytes(buf, avail > (int)sizeof(buf) ? sizeof(buf) : avail);
      if (n <= 0) continue;
      if (Update.write(buf, n) != (size_t)n) {
        Serial.printf("[ota] flash write failed: %s\n", Update.errorString());
        break;
      }
      got += n;
      lastData = millis();
      progress = (int)((int64_t)got * 100 / total);
      vTaskDelay(1);  // let the rest of the system breathe
    }
    http.end();
    if (got != total || !Update.end(true)) {
      char b[64];
      snprintf(b, sizeof(b), "Stopped at %d%% (%s)", progress, got != total ? "download" : Update.errorString());
      Update.abort();
      fail(b);
      goto done;
    }
    snprintf(msg, sizeof(msg), "Installed %s", newVer);
    Serial.printf("[ota] installed %s, restarting\n", newVer);
    state = OTA_RESTARTING;
    delay(1500);
    ESP.restart();
  }
done:
  delete client;
  vTaskDelete(nullptr);
}

void ota_loop() {
  if (started) return;
  if (!UPDATE_REPO[0]) {
    snprintf(msg, sizeof(msg), "Updates off (no repository set)");
    state = OTA_OFF;
    started = true;
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    connectedAt = 0;
    return;
  }
  if (!connectedAt) connectedAt = millis();
  if (millis() - connectedAt < 3000) return;  // let the connection settle
  started = true;
  state = OTA_CHECKING;
  snprintf(msg, sizeof(msg), "Checking...");
  xTaskCreatePinnedToCore(ota_task, "ota", 16384, (void *)0, 1, nullptr, 0);
}

static bool busy() { return state == OTA_CHECKING || state == OTA_DOWNLOADING || state == OTA_RESTARTING; }

bool ota_check_now() {
  if (busy() || !UPDATE_REPO[0]) return false;
  if (WiFi.status() != WL_CONNECTED) {
    snprintf(msg, sizeof(msg), "No WiFi - connect first");
    state = OTA_FAILED;
    return false;
  }
  started = true;  // the power-on check isn't needed now
  state = OTA_CHECKING;
  snprintf(msg, sizeof(msg), "Checking GitHub...");
  xTaskCreatePinnedToCore(ota_task, "ota", 16384, (void *)1, 1, nullptr, 0);
  return true;
}

bool ota_install_now() {
  if (state != OTA_AVAILABLE || !binUrl.length()) return false;
  state = OTA_DOWNLOADING;
  progress = 0;
  xTaskCreatePinnedToCore(ota_task, "ota", 16384, (void *)2, 1, nullptr, 0);
  return true;
}
