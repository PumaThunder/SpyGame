#include "game.h"
#include "cards.h"
#include <Preferences.h>
#include <esp_random.h>
#include <strings.h>
#include <string.h>

#define GAME_MAGIC 0x53505938  // "SPY8" - bump if the struct changes

GameState G;

int team_badge(int team) {
  if (team < 0 || team >= MAX_TEAMS) return 0;
  return G.teamBadge[team] < BADGE_COUNT ? G.teamBadge[team] : 0;
}
const char *team_name(int team) { return BADGE_NAMES[team_badge(team)]; }
uint32_t team_color(int team) { return BADGE_COLORS[team_badge(team)]; }

static Preferences prefs;
static uint32_t lastAutosave = 0;
static GameState lastWritten;  // copy of what's in flash, to skip identical writes

static void clear_game_progress() {
  for (int t = 0; t < MAX_TEAMS; t++) {
    G.teams[t] = {};
    G.teams[t].mission = -1;
    G.teams[t].claimer = -1;
  }
  memset(G.usedMissions, 0, sizeof(G.usedMissions));
  G.missionCounter = 0;
  G.eventCount = 0;
  memset(G.events, 0, sizeof(G.events));
  G.paused = 0;
  G.pausedAt = 0;
  for (int i = 0; i < MAX_PLAYERS; i++) G.players[i].compromised = 0;
}

void game_reset_all() {
  memset(&G, 0, sizeof(G));
  G.magic = GAME_MAGIC;
  G.phase = PHASE_SETUP;
  G.numPlayers = 6;
  G.numTeams = 2;
  for (int t = 0; t < MAX_TEAMS; t++) G.teamBadge[t] = t;
  clear_game_progress();
  game_save();
}

void game_load() {
  prefs.begin("spygame", false);
  size_t n = prefs.getBytesLength("state");
  if (n == sizeof(G)) {
    prefs.getBytes("state", &G, sizeof(G));
  }
  if (n != sizeof(G) || G.magic != GAME_MAGIC) {
    game_reset_all();
    game_flush(true);
  }
  memcpy(&lastWritten, &G, sizeof(G));
}

// Saving to flash pauses the whole chip for a few milliseconds, long enough to
// knock the RGB display out of step. So saves are batched: game_save() only
// marks the state as changed, and game_flush() (called every second) writes it
// once things have been quiet for a moment.
static bool dirty = false;
static uint32_t dirtySince = 0;

void game_save() {
  if (!dirty) dirtySince = millis();
  dirty = true;
}

static void write_now() {
  uint32_t now = clock_now();
  if (now) G.lastEpoch = now;
  dirty = false;
  lastAutosave = millis();
  if (memcmp(&lastWritten, &G, sizeof(G)) == 0) return;  // nothing new
  prefs.putBytes("state", &G, sizeof(G));
  memcpy(&lastWritten, &G, sizeof(G));
}

void game_flush(bool force) {
  if (force || (dirty && millis() - dirtySince > 2500)) write_now();
}

void game_begin_registration() {
  memset(G.players, 0, sizeof(G.players));
  G.registered = 0;
  G.presetNames = 0;
  G.phase = PHASE_SETUP;
  clear_game_progress();
  game_save();
}

int32_t game_time_left_s() {
  uint32_t now = G.paused ? G.pausedAt : clock_now();
  if (!now) return 0;
  int32_t left = (int32_t)(G.endEpoch - now);
  return left < 0 ? 0 : left;
}

void game_tick() {
  game_flush(false);
  if (G.phase != PHASE_RUNNING) return;
  if (!G.paused && clock_valid() && game_time_left_s() <= 0) {
    game_end_now();
    return;
  }
  // Clock checkpoint so a power blip doesn't lose much time. Kept infrequent
  // because every flash write briefly stalls the display.
  if (millis() - lastAutosave > 120000) write_now();
}

int game_find_player(const uint8_t *uid, uint8_t len) {
  for (int i = 0; i < G.registered; i++) {
    if (G.players[i].uidLen == len && memcmp(G.players[i].uid, uid, len) == 0) return i;
  }
  return -1;
}

int game_register_player(const uint8_t *uid, uint8_t len, const char *name, bool adult) {
  if (G.registered >= G.numPlayers || G.registered >= MAX_PLAYERS) return -1;
  if (game_find_player(uid, len) >= 0) return -1;
  Player &p = G.players[G.registered];
  char keep[MAX_NAME_LEN + 1];
  bool preset = G.presetNames && p.name[0];  // web setup: name already typed
  strncpy(keep, preset ? p.name : name, MAX_NAME_LEN);
  keep[MAX_NAME_LEN] = 0;
  uint8_t isAdult = preset ? p.adult : adult;
  memset(&p, 0, sizeof(p));
  p.uidLen = len > 7 ? 7 : len;
  memcpy(p.uid, uid, p.uidLen);
  strncpy(p.name, keep, MAX_NAME_LEN);
  p.adult = isAdult;
  p.team = -1;
  G.registered++;
  game_save();
  return G.registered - 1;
}

void game_undo_last_registration() {
  if (G.registered == 0) return;
  G.registered--;
  Player &p = G.players[G.registered];
  if (G.presetNames) {  // keep the typed name, just unlink the card
    memset(p.uid, 0, sizeof(p.uid));
    p.uidLen = 0;
    p.team = -1;
  } else {
    memset(&p, 0, sizeof(p));
  }
  for (int i = 0; i < G.numPlayers; i++) G.players[i].team = -1;
  game_save();
}

int game_count_adults(int upTo) {
  int a = 0;
  for (int i = 0; i < upTo && i < MAX_PLAYERS; i++) a += G.players[i].adult ? 1 : 0;
  return a;
}

// Agents whose names match someone who already has a linked card keep that
// card, so only new agents need to tap in. They go first in the list, because
// players[0..registered-1] are the linked ones.
void game_preset(const char names[][MAX_NAME_LEN + 1], const uint8_t *adult, int n, int teams, uint32_t endEpoch,
                 const int8_t *card) {
  static Player old[MAX_PLAYERS];
  int oldN = G.registered;
  memcpy(old, G.players, sizeof(old));
  bool taken[MAX_PLAYERS] = {};
  int match[MAX_PLAYERS];
  // A card picked from the library wins; an old card that's now someone's library pick isn't reused
  for (int k = 0; k < oldN; k++) {
    int slot = cards_find(old[k].uid, old[k].uidLen);
    for (int i = 0; card && slot >= 0 && i < n; i++)
      if (card[i] == slot) taken[k] = true;
  }
  for (int i = 0; i < n; i++) {
    match[i] = -1;
    if (card && card[i] >= 0) continue;
    for (int k = 0; k < oldN; k++)
      if (!taken[k] && old[k].uidLen && strcasecmp(old[k].name, names[i]) == 0) {
        match[i] = k;
        taken[k] = true;
        break;
      }
  }
  game_begin_registration();
  G.numPlayers = n;
  G.numTeams = teams;
  G.endEpoch = endEpoch;
  int slot = 0;
  for (int pass = 0; pass < 2; pass++)  // linked agents first, then the new ones
    for (int i = 0; i < n; i++) {
      const CardSlot *cs = (card && card[i] >= 0) ? cards_get(card[i]) : nullptr;
      if (cs && !cs->uidLen) cs = nullptr;
      bool linked = cs || match[i] >= 0;
      if (linked != (pass == 0)) continue;
      Player &p = G.players[slot++];
      if (cs) {
        memcpy(p.uid, cs->uid, sizeof(p.uid));
        p.uidLen = cs->uidLen;
        G.registered++;
      } else if (match[i] >= 0) {
        memcpy(p.uid, old[match[i]].uid, sizeof(p.uid));
        p.uidLen = old[match[i]].uidLen;
        G.registered++;
      }
      strncpy(p.name, names[i], MAX_NAME_LEN);
      p.adult = adult[i] ? 1 : 0;
      p.team = -1;
    }
  G.presetNames = 1;
  if (G.registered >= G.numPlayers) game_assign_teams();  // everyone's linked: straight to teams
  game_save();
}

bool game_select_next(int k) {
  if (!G.presetNames || k < G.registered || k >= G.numPlayers) return false;
  Player tmp = G.players[k];
  G.players[k] = G.players[G.registered];
  G.players[G.registered] = tmp;
  game_save();
  return true;
}

static void shuffle_ints(int *a, int n) {  // Fisher-Yates
  for (int i = n - 1; i > 0; i--) {
    int j = esp_random() % (i + 1);
    int t = a[i];
    a[i] = a[j];
    a[j] = t;
  }
}

// Adults are dealt out first, then kids carry on round the table. So as long
// as there are at least as many adults as teams, every team has an adult (no
// kids-only team), kids are spread out, and team sizes differ by at most one.
static bool name_is(const char *a, const char *b) { return strcasecmp(a, b) == 0; }

bool game_is_admin(int player) {
  return player >= 0 && player < G.registered && name_is(G.players[player].name, ADMIN_AGENT_NAME);
}

static bool keep_apart(int player) {  // must not share a team with the admin agent
  static const char *const names[] = KEEP_APART_NAMES;
  for (const char *n : names)
    if (name_is(G.players[player].name, n)) return true;
  return false;
}

// Moves any keep-apart agents off the admin agent's team by swapping them with
// someone else from another team, a grown-up for a grown-up and a kid for a
// kid, so the adult/kid spread stays the same.
static void separate_from_admin() {
  int admin = -1;
  for (int i = 0; i < G.registered; i++)
    if (game_is_admin(i)) admin = i;
  if (admin < 0) return;
  int at = G.players[admin].team;
  for (int p = 0; p < G.registered; p++) {
    if (p == admin || G.players[p].team != at || !keep_apart(p)) continue;
    int cand[MAX_PLAYERS], nc = 0, loose[MAX_PLAYERS], nl = 0;
    for (int q = 0; q < G.registered; q++) {
      if (G.players[q].team == at || q == admin || keep_apart(q)) continue;
      if (G.players[q].adult == G.players[p].adult) cand[nc++] = q;
      else loose[nl++] = q;
    }
    int q = nc ? cand[esp_random() % nc] : nl ? loose[esp_random() % nl] : -1;
    if (q < 0) continue;  // nobody to swap with (e.g. only one team)
    G.players[p].team = G.players[q].team;
    G.players[q].team = at;
  }
}

static void fix_claims() {  // a claim only stands if the claimer is still on that team
  for (int t = 0; t < G.numTeams; t++) {
    Team &tm = G.teams[t];
    if (tm.state == TM_CLAIMED && (tm.claimer < 0 || G.players[tm.claimer].team != t)) {
      tm.state = TM_ACTIVE;
      tm.claimer = -1;
    }
  }
}

void game_shuffle_players() {
  int order[MAX_PLAYERS], adults[MAX_PLAYERS], kids[MAX_PLAYERS];
  int na = 0, nk = 0;
  for (int i = 0; i < G.registered; i++) {
    if (G.players[i].adult) adults[na++] = i;
    else kids[nk++] = i;
  }
  shuffle_ints(adults, na);
  shuffle_ints(kids, nk);
  int n = 0;
  for (int i = 0; i < na; i++) order[n++] = adults[i];
  for (int i = 0; i < nk; i++) order[n++] = kids[i];
  int teamOf[MAX_TEAMS];  // random seat order, so team 1 isn't always the biggest
  for (int t = 0; t < G.numTeams; t++) teamOf[t] = t;
  shuffle_ints(teamOf, G.numTeams);
  for (int k = 0; k < n; k++) G.players[order[k]].team = teamOf[k % G.numTeams];
  separate_from_admin();
  fix_claims();
  game_save();
}

void game_set_team(int player, int team) {
  if (player < 0 || player >= G.registered || team < 0 || team >= G.numTeams) return;
  G.players[player].team = team;
  fix_claims();
  game_save();
}

void game_acknowledge_compromise(int player) {
  if (player < 0 || player >= G.registered || !G.players[player].compromised) return;
  G.players[player].compromised = 0;
  game_save();
}

void game_reset_scores() {
  for (int i = 0; i < MAX_PLAYERS; i++) G.players[i].compromised = 0;
  for (int t = 0; t < MAX_TEAMS; t++) {
    G.teams[t].score = 0;
    G.teams[t].completed = 0;
    G.teams[t].failed = 0;
  }
  G.eventCount = 0;
  memset(G.events, 0, sizeof(G.events));
  game_save();
}

void game_assign_teams() {
  game_shuffle_players();
  // Pick a random, different identity (name, colour, badge) for each team
  int ids[BADGE_COUNT];
  for (int i = 0; i < BADGE_COUNT; i++) ids[i] = i;
  for (int i = BADGE_COUNT - 1; i > 0; i--) {
    int j = esp_random() % (i + 1);
    int t = ids[i];
    ids[i] = ids[j];
    ids[j] = t;
  }
  for (int t = 0; t < MAX_TEAMS; t++) G.teamBadge[t] = ids[t];
  game_save();
}

int game_team_size(int team) {
  int n = 0;
  for (int i = 0; i < G.registered; i++)
    if (G.players[i].team == team) n++;
  return n;
}

void game_start() {
  clear_game_progress();
  G.phase = PHASE_RUNNING;
  game_save();
}

void game_end_now() {
  G.phase = PHASE_OVER;
  G.paused = 0;
  game_save();
}

void game_set_end(uint32_t epoch) {
  G.endEpoch = epoch;
  if (G.phase == PHASE_OVER && game_time_left_s() > 0) G.phase = PHASE_RUNNING;  // revive
  game_save();
}

void game_set_paused(bool p) {
  if (G.phase != PHASE_RUNNING || (bool)G.paused == p) return;
  uint32_t now = clock_now();
  if (p) {
    G.pausedAt = now;
  } else {
    if (G.pausedAt && now > G.pausedAt) G.endEpoch += now - G.pausedAt;  // give the paused time back
    G.pausedAt = 0;
  }
  G.paused = p ? 1 : 0;
  game_save();
}

int mission_points(int m) {
  if (m < 0 || m >= MISSION_COUNT) return 0;
  switch (MISSIONS[m].difficulty) {
    case 0: return POINTS_EASY;
    case 1: return POINTS_MEDIUM;
    default: return POINTS_HARD;
  }
}

const char *mission_difficulty_name(int m) {
  if (m < 0 || m >= MISSION_COUNT) return "";
  static const char *names[] = {"EASY", "MEDIUM", "HARD"};
  return names[MISSIONS[m].difficulty > 2 ? 2 : MISSIONS[m].difficulty];
}

static bool used(int m) { return G.usedMissions[m >> 3] & (1 << (m & 7)); }
static void mark_used(int m) { G.usedMissions[m >> 3] |= (1 << (m & 7)); }

int mission_penalty(int m) { return mission_points(m) * ABANDON_PENALTY_PCT / 100; }

static bool diff_ok(int m, int d) { return d < 0 || MISSIONS[m].difficulty == d || (d == 2 && MISSIONS[m].difficulty > 2); }

bool game_new_mission(int team, int difficulty) {
  if (team < 0 || team >= G.numTeams) return false;
  Team &t = G.teams[team];
  if (t.state != TM_NONE) return false;
  int count = MISSION_COUNT > 256 ? 256 : MISSION_COUNT;
  int freeList[256];
  int n = 0;
  for (int m = 0; m < count; m++)
    if (!used(m) && diff_ok(m, difficulty)) freeList[n++] = m;
  if (n == 0) {  // every mission of this level has been handed out - start recycling them
    for (int m = 0; m < count; m++)
      if (diff_ok(m, difficulty)) {
        G.usedMissions[m >> 3] &= ~(1 << (m & 7));
        freeList[n++] = m;
      }
  }
  if (n == 0) return false;  // no missions at this level at all
  int pick = freeList[esp_random() % n];
  mark_used(pick);
  t.mission = pick;
  t.state = TM_ACTIVE;
  t.claimer = -1;
  t.missionSerial = ++G.missionCounter;
  game_save();
  return true;
}

static void log_event(uint8_t type, int team, int agent, int other, int mission) {
  GameEvent &e = G.events[G.eventCount % MAX_EVENTS];
  e.at = clock_now();
  e.type = type;
  e.team = team;
  e.agent = agent;
  e.other = other;
  e.mission = mission;
  e.points = (type == EV_ABORTED) ? mission_penalty(mission) : (type == EV_COMPROMISED) ? COMPROMISE_POINTS : mission_points(mission);
  G.eventCount++;
}

int game_event_count() { return G.eventCount < MAX_EVENTS ? G.eventCount : MAX_EVENTS; }

static uint32_t logRev = 0;
uint32_t game_log_revision() { return logRev; }

bool game_remove_event(int i) {
  int n = game_event_count();
  if (i < 0 || i >= n) return false;
  GameEvent &e = G.events[(G.eventCount - n + i) % MAX_EVENTS];
  if (e.type & EV_REMOVED) return false;
  auto team_ok = [](int t) { return t >= 0 && t < G.numTeams; };
  switch (e.type) {
    case EV_COMPLETED:
      if (team_ok(e.team)) {
        G.teams[e.team].score -= e.points;
        if (G.teams[e.team].completed) G.teams[e.team].completed--;
      }
      break;
    case EV_FAILED:
      if (team_ok(e.other)) G.teams[e.other].score -= e.points;
      if (team_ok(e.team) && G.teams[e.team].failed) G.teams[e.team].failed--;
      break;
    case EV_ABORTED:
      if (team_ok(e.team)) {
        G.teams[e.team].score += e.points;
        if (G.teams[e.team].failed) G.teams[e.team].failed--;
      }
      break;
    case EV_COMPROMISED:
      if (team_ok(e.team)) G.teams[e.team].score -= e.points;
      if (e.other >= 0 && e.other < G.registered) {
        int vt = G.players[e.other].team;
        if (team_ok(vt)) G.teams[vt].score += e.points;
        G.players[e.other].compromised = 0;  // they don't need to see the warning now
      }
      break;
    case EV_ADJUSTED:
      if (team_ok(e.team)) G.teams[e.team].score -= e.points;
      break;
  }
  e.type |= EV_REMOVED;
  logRev++;
  game_save();
  return true;
}

void game_adjust_points(int team, int points) {
  if (team < 0 || team >= G.numTeams || !points) return;
  G.teams[team].score += points;
  GameEvent &e = G.events[G.eventCount % MAX_EVENTS];
  e.at = clock_now();
  e.type = EV_ADJUSTED;
  e.team = team;
  e.agent = -1;
  e.other = -1;
  e.mission = -1;
  e.points = points;
  G.eventCount++;
  game_save();
}

const GameEvent *game_event(int i) {
  int n = game_event_count();
  if (i < 0 || i >= n) return nullptr;
  int first = G.eventCount - n;
  return &G.events[(first + i) % MAX_EVENTS];
}

bool game_claim(int team, int player) {
  Team &t = G.teams[team];
  if (t.state != TM_ACTIVE) return false;
  if (game_team_size(team) < 2) {  // nobody to confirm
    t.claimer = player;
    return game_confirm(team, -1);
  }
  t.state = TM_CLAIMED;
  t.claimer = player;
  game_save();
  return true;
}

bool game_unclaim(int team) {
  Team &t = G.teams[team];
  if (t.state != TM_CLAIMED) return false;
  t.state = TM_ACTIVE;
  t.claimer = -1;
  game_save();
  return true;
}

bool game_confirm(int team, int confirmer) {
  Team &t = G.teams[team];
  if (t.state == TM_NONE) return false;
  log_event(EV_COMPLETED, team, t.claimer, confirmer, t.mission);
  t.score += mission_points(t.mission);
  t.completed++;
  t.mission = -1;
  t.state = TM_NONE;
  t.claimer = -1;
  game_save();
  return true;
}

bool game_fail(int team, int spotter, int agent) {
  Team &t = G.teams[team];
  if (t.state == TM_NONE) return false;
  bool spotted = spotter >= 0 && spotter < G.numTeams && spotter != team;
  log_event(spotted ? EV_FAILED : EV_ABORTED, team, agent, spotted ? spotter : -1, t.mission);
  if (spotted) {
    G.teams[spotter].score += mission_points(t.mission);
  } else {
    t.score -= mission_penalty(t.mission);  // gave up
  }
  t.failed++;
  t.mission = -1;
  t.state = TM_NONE;
  t.claimer = -1;
  game_save();
  return true;
}

CompromiseResult game_compromise(int attacker, int victim) {
  if (attacker == victim || attacker < 0 || victim < 0) return CMP_SELF;
  int ta = G.players[attacker].team, tv = G.players[victim].team;
  if (ta < 0 || tv < 0) return CMP_SELF;
  if (ta == tv) return CMP_SAME_TEAM;
  // Can't be hit again until they've signed in and acknowledged the last one
  if (G.players[victim].compromised) return CMP_NOT_BACK;
  G.players[victim].compromised = 1;
  log_event(EV_COMPROMISED, ta, attacker, victim, -1);
  G.teams[ta].score += COMPROMISE_POINTS;
  G.teams[tv].score -= COMPROMISE_POINTS;
  game_save();
  return CMP_OK;
}

void game_ranking(int *order) {
  for (int i = 0; i < G.numTeams; i++) order[i] = i;
  for (int i = 1; i < G.numTeams; i++) {  // insertion sort, highest score first
    int v = order[i], j = i - 1;
    while (j >= 0 && G.teams[order[j]].score < G.teams[v].score) {
      order[j + 1] = order[j];
      j--;
    }
    order[j + 1] = v;
  }
}
