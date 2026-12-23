// ============================================================================
//  SpyGame - game state, rules and persistence
// ============================================================================
#pragma once
#include <Arduino.h>
#include "config.h"
#include "missions.h"
#include "clock.h"
#include "badges.h"

enum Phase : uint8_t {
  PHASE_SETUP = 0,  // wifi / settings / registration / team reveal
  PHASE_RUNNING = 1,
  PHASE_OVER = 2,
};

enum TeamMissionState : uint8_t {
  TM_NONE = 0,     // team has no mission, can take a new one
  TM_ACTIVE = 1,   // mission accepted, in progress
  TM_CLAIMED = 2,  // one agent says it's done, waiting for a teammate to confirm
};

struct Player {
  uint8_t uid[7];
  uint8_t uidLen;
  char name[MAX_NAME_LEN + 1];
  int8_t team;
  uint8_t adult;  // 1 = grown-up, 0 = kid
  uint8_t compromised;  // 1 = compromised and hasn't scanned in to see it yet
};

struct Team {
  int32_t score;
  int16_t mission;         // index into MISSIONS, -1 = none
  uint8_t state;           // TeamMissionState
  int8_t claimer;          // player index who claimed completion
  uint16_t missionSerial;  // the "TOP SECRET // 042" number
  uint16_t completed;
  uint16_t failed;
};

enum EventType : uint8_t {
  EV_COMPLETED = 1,  // agent claimed, teammate confirmed
  EV_FAILED = 2,     // agent was spotted by another team
  EV_ABORTED = 3,    // agent gave up: their team loses ABANDON_PENALTY_PCT of the points
  EV_COMPROMISED = 4,  // agent scanned another team's card: team = attacker's team,
                       // agent = attacker, other = the compromised agent
  EV_ADJUSTED = 5,   // game master added or docked points: team, points (+/-)
};
#define EV_REMOVED 0x80  // flag on type: the game master removed this entry (points undone)

enum CompromiseResult { CMP_OK = 0, CMP_SELF, CMP_SAME_TEAM, CMP_NOT_BACK };  // NOT_BACK: hasn't signed in since last hit

// One line of the mission log shown on the big-screen scoreboard
struct GameEvent {
  uint32_t at;      // UTC epoch when it happened
  int16_t mission;
  int16_t points;
  uint8_t type;     // EventType
  int8_t team;      // team that had the mission
  int8_t agent;     // agent who completed / failed it
  int8_t other;     // EV_COMPLETED: confirming agent, EV_FAILED: spotting team
};

#define MAX_EVENTS 60

struct GameState {
  uint32_t magic;
  uint8_t phase;
  uint8_t numPlayers;
  uint8_t numTeams;
  uint8_t registered;
  uint8_t paused;
  uint8_t presetNames;  // 1 = agent names were typed on the web setup page
  uint8_t _pad[2];
  uint32_t endEpoch;    // UTC time the game ends
  uint32_t pausedAt;    // UTC time the game was paused (0 if not paused)
  uint32_t lastEpoch;   // last known wall-clock time, saved for power cuts
  uint16_t missionCounter;
  uint8_t usedMissions[32];  // bitset, up to 256 missions
  Player players[MAX_PLAYERS];
  Team teams[MAX_TEAMS];
  uint8_t teamBadge[MAX_TEAMS];  // which of the 12 identities each team uses
  uint16_t eventCount;          // total events ever logged (for the web page)
  GameEvent events[MAX_EVENTS]; // ring buffer of the most recent events
};

extern GameState G;

// Each game team gets one of the 12 badge identities (see badges.h),
// picked at random whenever teams are assigned.
const char *team_name(int team);
uint32_t team_color(int team);
int team_badge(int team);

void game_load();
void game_save();               // mark state changed (written to flash shortly after)
void game_flush(bool force);   // write pending changes now if due (or always if force)
void game_reset_all();           // wipe everything, back to setup
void game_begin_registration();  // keep settings, clear players
void game_tick();                // call often: checks the clock, autosaves

int game_find_player(const uint8_t *uid, uint8_t len);
int game_register_player(const uint8_t *uid, uint8_t len, const char *name, bool adult);
void game_undo_last_registration();

// Web setup: names typed on the setup page, cards linked afterwards on the device.
// card[i] = card-library slot for agent i, or -1 to tap a tag during linking (nullptr = all -1)
void game_preset(const char names[][MAX_NAME_LEN + 1], const uint8_t *adult, int n, int teams, uint32_t endEpoch,
                 const int8_t *card = nullptr);
int game_count_adults(int upTo);  // adults among players[0..upTo)
bool game_select_next(int k);  // make preset agent k the next one to link
void game_assign_teams();     // shuffle agents AND pick new team identities
void game_shuffle_players();   // shuffle agents only (keeps team names, badges and scores)
void game_set_team(int player, int team);
void game_acknowledge_compromise(int player);  // they've seen the "you were compromised" screen
void game_reset_scores();      // all scores and the mission log back to zero
bool game_is_admin(int player);
void game_start();
void game_end_now();
void game_set_end(uint32_t epoch);  // also revives a finished game if moved later
void game_set_paused(bool p);

int32_t game_time_left_s();
int game_team_size(int team);

int mission_points(int missionIndex);
const char *mission_difficulty_name(int missionIndex);

// Mission flow for a team. All return true on success.
bool game_new_mission(int team, int difficulty = -1);  // 0 easy, 1 medium, 2 hard, -1 any
int mission_penalty(int missionIndex);                 // points lost for giving up
bool game_claim(int team, int player);
bool game_unclaim(int team);
bool game_confirm(int team, int confirmer);  // awards points to team
bool game_fail(int team, int spotter, int agent);  // spotter = team index, or -1 for "nobody"
// Agent `attacker` scanned agent `victim`'s card: moves COMPROMISE_POINTS between their teams.
CompromiseResult game_compromise(int attacker, int victim);
bool game_remove_event(int i);         // undo entry i of the log (0 = oldest) and its points
void game_adjust_points(int team, int points);  // game master bonus / penalty, logged
uint32_t game_log_revision();          // changes whenever an entry is removed

// Mission log: i = 0 is the oldest kept event. Returns nullptr past the end.
int game_event_count();  // number currently kept (<= MAX_EVENTS)
const GameEvent *game_event(int i);

// Ranking: fills order[] with team indexes sorted by score (desc).
void game_ranking(int *order);
