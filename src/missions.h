// ============================================================================
//  SpyGame - mission list
//  Add, remove or edit missions freely. Difficulty: 0 = easy, 1 = medium,
//  2 = hard. Points come from POINTS_EASY / MEDIUM / HARD in config.h.
//  Keep each mission under about 150 characters so it fits on screen.
// ============================================================================
#pragma once
#include <stdint.h>

struct Mission {
  uint8_t difficulty;
  const char *text;
};

static const Mission MISSIONS[] = {
    // ---------------- EASY ----------------
    {0, "Get someone to take a selfie with you."},
    {0, "Get someone to tell you what they had for breakfast."},
    {0, "Get someone to tell you their favourite colour."},
    {0, "Get someone to give you a high five."},
    {0, "Get someone to tell you the name of their first pet (or the pet they wish they had)."},
    {0, "Get someone to tell you their favourite animal."},
    {0, "Get someone to tell you what they want to be when they grow up."},
    {0, "Get someone to tell you their favourite food."},
    {0, "Get someone to show you their best dance move."},
    {0, "Get someone to tell you a joke."},
    {0, "Get someone to tell you their middle name."},
    {0, "Get someone to tell you their favourite film."},
    {0, "Get someone to do a thumbs up at the same time as you."},
    {0, "Get someone to tell you what day of the week they were born on (or guess it)."},
    {0, "Get someone to name three fruits."},
    {0, "Get someone to tell you their shoe size."},
    {0, "Get someone to count to five in another language."},
    {0, "Get someone to tell you their favourite song."},
    {0, "Get someone to tell you which superpower they would choose."},
    {0, "Get someone to make their best animal noise."},

    // ---------------- MEDIUM ----------------
    {1, "Get another agent to say the word \u201cpenguin\u201d without directly asking them to say it."},
    {1, "Get someone to sing one line of a song."},
    {1, "Get someone to swap a shoe with you for 10 seconds."},
    {1, "Get someone to hop on one foot five times."},
    {1, "Get someone to tell you the name of their teacher."},
    {1, "Get someone to say \u201cbanana\u201d without you saying it first."},
    {1, "Get someone to do a silly walk across the room."},
    {1, "Get someone to draw you a quick picture of a cat."},
    {1, "Get someone to tell you three things that are blue."},
    {1, "Get someone to spell their name backwards."},
    {1, "Get someone to pull their funniest face for a photo."},
    {1, "Get someone to say the alphabet backwards from G."},
    {1, "Get someone to tell you about the best present they ever got."},
    {1, "Get someone to do 5 star jumps with you."},
    {1, "Get someone to say \u201cabsolutely\u201d in a normal conversation."},
    {1, "Get someone to name all the people on their team (without telling them why)."},
    {1, "Get someone to give you something blue to hold."},
    {1, "Get someone to whisper a secret to you."},
    {1, "Get someone to tell you what time it is without you asking for the time."},
    {1, "Get two people to shake hands with each other."},

    // ---------------- HARD ----------------
    {2, "Get someone to say the word \u201csubmarine\u201d without saying it yourself."},
    {2, "Get three different people to tell you their favourite pizza topping."},
    {2, "Get someone to sit on the floor without asking them to."},
    {2, "Get someone to sing \u201cHappy Birthday\u201d to you."},
    {2, "Get someone to give you a piggyback (or offer to)."},
    {2, "Get someone to do a cartwheel or a forward roll."},
    {2, "Get a grown-up to tell you about their first job."},
    {2, "Get someone to tie your shoelace for you."},
    {2, "Get someone to talk like a robot for 10 seconds."},
    {2, "Get someone to say \u201cmission accomplished\u201d without you saying it first."},
    {2, "Get someone to give you a compliment without asking for one."},
    {2, "Get two people to have a staring contest."},
    {2, "Get someone to tell you their full name, including middle name, without asking for it directly."},
    {2, "Get three people to stand in a line from shortest to tallest."},
    {2, "Get someone to follow you to the other side of the room without saying why."},
};

static const int MISSION_COUNT = sizeof(MISSIONS) / sizeof(MISSIONS[0]);
