// WiFi + a live scoreboard web page at http://spygame.local (or the IP).
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include "config.h"
#include "game.h"
#include "hw.h"
#include "web_page.h"
#include "clock.h"
#include "ui.h"
#include "setup_page.h"
#include "cards_page.h"
#include "cards.h"

static Preferences wprefs;
static WebServer server(80);
static bool serverStarted = false;
static bool scanStarted = false;
static String savedSsid, savedPass;
static bool connectRequested = false;
static volatile int lastReason = 0;  // CONNECT pressed: leave the radio alone

static String json_escape(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

static String jstr(const char *s) { return "\"" + json_escape(s) + "\""; }

static const char *agent_name(int i) { return (i >= 0 && i < G.registered) ? G.players[i].name : ""; }

static void handle_api() {
  String j;
  j.reserve(4096);
  j = "{\"phase\":" + String(G.phase) + ",\"paused\":" + String(G.paused) +
      ",\"timeLeft\":" + String(game_time_left_s()) + ",\"endEpoch\":" + String(G.endEpoch) +
      ",\"now\":" + String(clock_now()) + ",\"clock\":" + String((int)clock_source()) +
      ",\"eventCount\":" + String(G.eventCount) + ",\"teams\":[";
  for (int t = 0; t < G.numTeams; t++) {
    if (t) j += ",";
    char col[8];
    snprintf(col, sizeof(col), "#%06lX", (unsigned long)team_color(t));
    j += "{\"name\":" + jstr(team_name(t)) + ",\"badge\":" + String(team_badge(t)) + ",\"color\":\"" + col + "\",\"score\":" + String(G.teams[t].score) +
         ",\"done\":" + String(G.teams[t].completed) + ",\"failed\":" + String(G.teams[t].failed) + ",\"agents\":[";
    bool first = true;
    for (int i = 0; i < G.registered; i++) {
      if (G.players[i].team != t) continue;
      if (!first) j += ",";
      j += jstr(G.players[i].name);
      first = false;
    }
    j += "]}";
  }
  j += "],\"unassigned\":[";
  bool first = true;
  for (int i = 0; i < G.registered; i++) {
    if (G.players[i].team >= 0) continue;
    if (!first) j += ",";
    j += jstr(G.players[i].name);
    first = false;
  }
  j += "],\"rev\":" + String(game_log_revision()) + ",\"events\":[";
  int n = game_event_count();
  bool firstEv = true;
  for (int i = 0; i < n; i++) {
    const GameEvent *e = game_event(i);
    if (e->type & EV_REMOVED) continue;  // removed by the game master
    if (!firstEv) j += ",";
    firstEv = false;
    j += "{\"t\":" + String(e->at) + ",\"type\":" + String(e->type) + ",\"team\":" + String(e->team) +
         ",\"agent\":" + jstr(agent_name(e->agent)) + ",\"pts\":" + String(e->points);
    if (e->type == EV_COMPLETED) j += ",\"other\":" + jstr(agent_name(e->other));
    if (e->type == EV_FAILED) j += ",\"spot\":" + String(e->other);
    if (e->type == EV_COMPROMISED && e->other >= 0 && e->other < G.registered)
      j += ",\"victim\":" + jstr(agent_name(e->other)) + ",\"vteam\":" + String(G.players[e->other].team);
    bool valid = e->mission >= 0 && e->mission < MISSION_COUNT;
    j += ",\"mission\":" + jstr(valid ? MISSIONS[e->mission].text : "") +
         ",\"diff\":" + jstr(mission_difficulty_name(e->mission)) + "}";
  }
  j += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

// ---------------------------------------------------------- web setup ----
static void send_err(int code, const char *msg) {
  server.send(code, "application/json", "{\"error\":" + jstr(msg) + "}");
}

static String cards_json() {
  String j = "[";
  for (int i = 0; i < cards_count(); i++) {
    const CardSlot *c = cards_get(i);
    if (!c->name[0]) continue;  // removed slot
    char col[8];
    snprintf(col, sizeof(col), "#%06lX", (unsigned long)c->color);
    if (j.length() > 1) j += ",";
    j += "{\"i\":" + String(i) + ",\"name\":" + jstr(c->name) + ",\"color\":\"" + col +
         "\",\"linked\":" + String(c->uidLen ? 1 : 0) + "}";
  }
  return j + "]";
}

static void send_cards() {
  String j = "{\"armed\":" + String(cards_armed()) + ",\"slots\":" + String(CARD_SLOTS) +
             ",\"maxName\":" + String(CARD_NAME_LEN) + ",\"nfc\":" + String(nfc_ok() ? 1 : 0) +
             ",\"cards\":" + cards_json() + "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

// POST /api/cards/set i=K name=.. color=#RRGGBB   (name "" removes the slot)
static void handle_cards_set() {
  int i = server.arg("i").toInt();
  String nm = server.arg("name");
  nm.trim();
  String c = server.arg("color");
  if (c.startsWith("#")) c = c.substring(1);
  if (!cards_set(i, nm.c_str(), strtoul(c.c_str(), nullptr, 16))) return send_err(400, "Bad card slot");
  send_cards();
}
static void handle_cards_arm() {
  if (!cards_arm(server.arg("i").toInt())) return send_err(400, "Give that card a name first");
  send_cards();
}
static void handle_cards_unlink() {
  if (!cards_unlink(server.arg("i").toInt())) return send_err(400, "Bad card slot");
  send_cards();
}

static void handle_setup_state() {
  String j;
  j.reserve(2048);
  j = "{\"phase\":" + String(G.phase) + ",\"preset\":" + String(G.presetNames) +
      ",\"registered\":" + String(G.registered) + ",\"numPlayers\":" + String(G.numPlayers) +
      ",\"numTeams\":" + String(G.numTeams) + ",\"endEpoch\":" + String(G.endEpoch) +
      ",\"now\":" + String(clock_now()) + ",\"clockOk\":" + String(clock_valid() ? 1 : 0) +
      ",\"nfc\":" + String(nfc_ok() ? 1 : 0) + ",\"maxPlayers\":" + String(MAX_PLAYERS) +
      ",\"maxTeams\":" + String(MAX_TEAMS) + ",\"maxName\":" + String(MAX_NAME_LEN) + ",\"agents\":[";
  int n = G.presetNames ? G.numPlayers : G.registered;
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    int cs = i < G.registered ? cards_find(G.players[i].uid, G.players[i].uidLen) : -1;
    j += "{\"name\":" + jstr(G.players[i].name) + ",\"adult\":" + String(G.players[i].adult) +
         ",\"linked\":" + String(i < G.registered ? 1 : 0) + ",\"team\":" + String(G.players[i].team) +
         ",\"card\":" + String(cs) + "}";
  }
  j += "],\"cards\":" + cards_json();
  j += ",\"teams\":[";
  for (int t = 0; t < G.numTeams; t++) {
    if (t) j += ",";
    char col[8];
    snprintf(col, sizeof(col), "#%06lX", (unsigned long)team_color(t));
    j += "{\"name\":" + jstr(team_name(t)) + ",\"badge\":" + String(team_badge(t)) + ",\"color\":\"" + col + "\"}";
  }
  j += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

// POST /api/setup  names=<one per line>  adult=<"1"/"0" per name>  teams=N  end=<epoch>  now=<epoch>  force=1
static void handle_setup_post() {
  if (G.phase != PHASE_SETUP && server.arg("force") != "1") return send_err(409, "A game is in progress");
  static char names[MAX_PLAYERS][MAX_NAME_LEN + 1];
  uint8_t adult[MAX_PLAYERS];
  String all = server.arg("names"), ad = server.arg("adult");
  int n = 0, start = 0;
  all += "\n";
  for (int i = 0; i < (int)all.length(); i++) {
    if (all[i] != '\n') continue;
    String nm = all.substring(start, i);
    start = i + 1;
    nm.trim();
    if (!nm.length()) continue;
    if (n >= MAX_PLAYERS) return send_err(400, "Too many agents");
    strncpy(names[n], nm.c_str(), MAX_NAME_LEN);
    names[n][MAX_NAME_LEN] = 0;
    adult[n] = (n < (int)ad.length() && ad[n] == '1') ? 1 : 0;
    n++;
  }
  int teams = server.arg("teams").toInt();
  uint32_t end = strtoul(server.arg("end").c_str(), nullptr, 10);
  uint32_t browserNow = strtoul(server.arg("now").c_str(), nullptr, 10);
  if (n < MIN_PLAYERS * 2) return send_err(400, "Add at least 4 agents");
  int maxT = n / 2 > MAX_TEAMS ? MAX_TEAMS : n / 2;
  if (teams < MIN_TEAMS || teams > maxT) return send_err(400, "That number of teams doesn't fit the agents");
  // No internet time yet? Borrow the browser's clock.
  if (browserNow > 1700000000UL && clock_source() != CLOCK_NTP) clock_set_manual(browserNow);
  uint32_t now = clock_now();
  if (!end || end <= now + 60) return send_err(400, "The end time must be in the future");
  // card=<slot or -1 per agent, comma separated>
  int8_t card[MAX_PLAYERS];
  String cl = server.arg("card");
  int pos = 0;
  for (int i = 0; i < n; i++) {
    int comma = cl.indexOf(',', pos);
    String v = comma < 0 ? cl.substring(pos) : cl.substring(pos, comma);
    pos = comma < 0 ? cl.length() : comma + 1;
    card[i] = v.length() ? (int8_t)v.toInt() : -1;
    if (card[i] >= 0) {
      const CardSlot *cs = cards_get(card[i]);
      if (!cs || !cs->uidLen) card[i] = -1;
      for (int k = 0; k < i; k++)
        if (card[i] >= 0 && card[k] == card[i]) return send_err(400, "Two agents have the same card");
    }
  }
  game_preset(names, adult, n, teams, end, card);
  ui_web_setup_started();
  handle_setup_state();
}

// POST /api/setup/next i=K  -> agent K is the next card to link
static void handle_setup_next() {
  if (G.phase != PHASE_SETUP || !game_select_next(server.arg("i").toInt())) return send_err(400, "Can't pick that agent");
  ui_web_refresh();
  handle_setup_state();
}

static void handle_setup_undo() {
  if (G.phase != PHASE_SETUP || G.registered == 0) return send_err(400, "Nothing to undo");
  game_undo_last_registration();
  ui_web_refresh();
  handle_setup_state();
}

static void handle_setup_shuffle() {
  if (!ui_web_shuffle()) return send_err(400, "Link every agent's card first");
  handle_setup_state();
}

static void handle_setup_start() {
  const char *err = ui_web_start();
  if (err) return send_err(400, err);
  handle_setup_state();
}

static void start_server() {
  if (serverStarted) return;
  server.on("/", []() { server.send_P(200, "text/html", SCOREBOARD_HTML); });
  server.on("/api", handle_api);
  server.on("/setup", []() { server.send_P(200, "text/html", SETUP_HTML); });
  server.on("/api/setup", HTTP_GET, handle_setup_state);
  server.on("/api/setup", HTTP_POST, handle_setup_post);
  server.on("/api/setup/next", HTTP_POST, handle_setup_next);
  server.on("/api/setup/undo", HTTP_POST, handle_setup_undo);
  server.on("/api/setup/shuffle", HTTP_POST, handle_setup_shuffle);
  server.on("/api/setup/start", HTTP_POST, handle_setup_start);
  server.on("/cards", []() { server.send_P(200, "text/html", CARDS_HTML); });
  server.on("/api/cards", HTTP_GET, send_cards);
  server.on("/api/cards/set", HTTP_POST, handle_cards_set);
  server.on("/api/cards/arm", HTTP_POST, handle_cards_arm);
  server.on("/api/cards/unlink", HTTP_POST, handle_cards_unlink);
  // Team badge art: /badge/0.webp ... /badge/11.webp
  for (int i = 0; i < BADGE_COUNT; i++) {
    static char paths[BADGE_COUNT][20];
    snprintf(paths[i], sizeof(paths[i]), "/badge/%d.webp", i);
    server.on(paths[i], [i]() {
      server.sendHeader("Cache-Control", "max-age=86400");
      server.send_P(200, "image/webp", (const char *)BADGE_WEBP[i], BADGE_WEBP_LEN[i]);
    });
  }
  server.begin();
  MDNS.begin(HOSTNAME);
  MDNS.addService("http", "tcp", 80);
  serverStarted = true;
  Serial.printf("[net] scoreboard at http://%s.local  (http://%s)\n", HOSTNAME, WiFi.localIP().toString().c_str());
}

static void wifi_event(WiFiEvent_t ev, WiFiEventInfo_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) lastReason = info.wifi_sta_disconnected.reason;
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
    Serial.printf("[net] WiFi disconnected, reason %d\n", info.wifi_sta_disconnected.reason);
  else if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP)
    Serial.printf("[net] WiFi connected, IP %s\n", WiFi.localIP().toString().c_str());
}

void net_init() {
  WiFi.onEvent(wifi_event);
  wprefs.begin("wifi", false);
  savedSsid = wprefs.getString("ssid", "");
  savedPass = wprefs.getString("pass", "");
  WiFi.persistent(false);  // we store credentials ourselves; avoids extra flash writes
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  if (savedSsid.length()) WiFi.begin(savedSsid.c_str(), savedPass.c_str());
}

void net_loop() {
  if (WiFi.status() == WL_CONNECTED) {
    start_server();
    server.handleClient();
  }
}

bool net_connected() { return WiFi.status() == WL_CONNECTED; }
String net_ip() { return WiFi.localIP().toString(); }
int net_rssi() { return WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0; }
bool net_has_saved() { return savedSsid.length() > 0; }
String net_saved_ssid() { return savedSsid; }
String net_saved_pass() { return savedPass; }

void net_connect(const char *ssid, const char *pass) {
  connectRequested = true;
  lastReason = 0;
  savedSsid = ssid;
  savedPass = pass;
  wprefs.putString("ssid", savedSsid);
  wprefs.putString("pass", savedPass);
  WiFi.disconnect(false, true);  // also clears any half-finished attempt
  delay(100);
  Serial.printf("[net] connecting to \"%s\" (password %u characters)\n", ssid, (unsigned)strlen(pass));
  WiFi.begin(ssid, pass);
}

void net_forget() {
  wprefs.clear();
  savedSsid = "";
  savedPass = "";
  WiFi.disconnect();
}

static uint8_t scanRetries = 0;
static uint32_t scanStartMs = 0;
static int scanFinal = -1;  // result once the scan has finished (-1 = still running)

static void begin_scan() {
  WiFi.scanDelete();
  // A pending connection attempt can block scanning, so pause it while we scan
  // (only if we aren't connected). It's restarted once, when the scan finishes.
  if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false, false);
  int16_t r = WiFi.scanNetworks(true /* async */, true /* show hidden */);
  scanStartMs = millis();
  Serial.printf("[net] WiFi scan started (%d), free internal RAM %u\n", r,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

static void scan_finished(int n) {
  scanFinal = n;
  // Pick the saved network back up, unless someone pressed CONNECT meanwhile
  if (savedSsid.length() && WiFi.status() != WL_CONNECTED && !connectRequested)
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
}

void net_start_scan() {
  scanRetries = 0;
  scanFinal = -1;
  connectRequested = false;
  begin_scan();
  scanStarted = true;
}

// Safe to call as often as you like: once the scan has finished it just
// returns the same answer and never touches the WiFi connection again.
int net_scan_result() {
  if (!scanStarted) return -2;
  if (scanFinal >= 0) return scanFinal;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    if (millis() - scanStartMs < 15000) return -1;
    n = WIFI_SCAN_FAILED;  // stuck: treat as failed and retry
  }
  if (n == WIFI_SCAN_FAILED || n == 0) {
    if (scanRetries < 3 && !connectRequested) {  // the radio can be busy for a moment: try again
      Serial.printf("[net] WiFi scan %s, retrying\n", n == 0 ? "found nothing" : "failed");
      scanRetries++;
      begin_scan();
      return -1;
    }
    Serial.println("[net] WiFi scan gave up");
    scan_finished(0);
    return 0;
  }
  if (n < 0) n = 0;
  Serial.printf("[net] WiFi scan found %d networks\n", n);
  scan_finished(n);
  return n;
}

String net_scan_ssid(int i) { return WiFi.SSID(i); }

// Why the last connection attempt failed, in words for the setup screen
const char *net_fail_reason() {
  switch (lastReason) {
    case 2: case 15: case 202: case 204: return "WRONG PASSWORD?";
    case 201: return "NETWORK NOT FOUND - MOVE CLOSER";
    case 0: return "NO ANSWER FROM THE ROUTER";
    default: {
      static char buf[40];
      snprintf(buf, sizeof(buf), "COULD NOT CONNECT (CODE %d)", lastReason);
      return buf;
    }
  }
}
