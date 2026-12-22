#include "ota.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include <WiFi.h>
#include "config.h"
#include "game.h"
#include "version.h"

extern const uint8_t CA_BUNDLE[];
extern const size_t CA_BUNDLE_LEN;

static volatile OtaState state = OTA_IDLE;
static volatile int progress = 0;
static char newVer[24] = "";
static char msg[64] = "Not checked yet";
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

static void ota_task(void *) {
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

  // 1. What's the latest release?
  String url = String("https://api.github.com/repos/") + UPDATE_REPO + "/releases/latest";
  if (!http.begin(*client, url)) {
    fail("Couldn't reach GitHub");
    goto done;
  }
  http.addHeader("Accept", "application/vnd.github+json");
  {
    int code = http.GET();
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
    String bin;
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
    if (G.phase == PHASE_RUNNING) {  // checked again in case a game started meanwhile
      snprintf(msg, sizeof(msg), "%s available (game running)", tag.c_str());
      state = OTA_UP_TO_DATE;
      goto done;
    }

    // 2. Download it straight into the spare app slot
    state = OTA_DOWNLOADING;
    progress = 0;
    String at = bin;
    int total = 0;
    for (int hop = 0; hop < 5; hop++) {  // github.com -> GitHub's file server
      client->stop();
      if (!http.begin(*client, at)) {
        fail("Couldn't start the download");
        goto done;
      }
      code = http.GET();
      Serial.printf("[ota] GET %.60s... -> %d\n", at.c_str(), code);
      if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
        at = http.getLocation();
        http.end();
        if (!at.length()) break;
        continue;
      }
      break;
    }
    total = http.getSize();
    if (code != 200 || total <= 0) {
      http.end();
      char b[48];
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
  if (G.phase == PHASE_RUNNING) {  // never interrupt a game
    snprintf(msg, sizeof(msg), "Not checked (game running)");
    state = OTA_OFF;
    return;
  }
  state = OTA_CHECKING;
  snprintf(msg, sizeof(msg), "Checking...");
  xTaskCreatePinnedToCore(ota_task, "ota", 16384, nullptr, 1, nullptr, 0);
}
