#include "lazy_text.h"

#include <stdio.h>

void lazy_time(int hour, int min, lazy_time_t *out)
{
    static const char *const HOURS[12] = {"twelve", "one", "two", "three", "four", "five",
                                          "six", "seven", "eight", "nine", "ten", "eleven"};
    static const char *const MINUTES[7] = {"", "five", "ten", "quarter", "twenty", "twenty-five", "half"};

    out->intro = min % 5 >= 3 ? "It's nearly" : "It's about";
    int t = (hour * 60 + min + 2) / 5 * 5;
    int m = t % 60;
    int h = (t / 60 + (m > 30)) % 24; /* the hour that is named */
    const char *name = HOURS[h % 12];

    if (m == 0) {
        bool special = h % 12 == 0;
        snprintf(out->line1, sizeof(out->line1), "%s", h == 0 ? "midnight" : h == 12 ? "noon" : name);
        snprintf(out->line2, sizeof(out->line2), "%s", special ? "" : "o'clock");
    } else {
        bool to = m > 30;
        snprintf(out->line1, sizeof(out->line1), "%s", MINUTES[(to ? 60 - m : m) / 5]);
        snprintf(out->line2, sizeof(out->line2), "%s %s", to ? "to" : "past",
                 to && h == 0 ? "midnight" : to && h == 12 ? "noon" : name);
    }
}

/* Days of the week, bit 0 = Sunday as in tm_wday. */
#define ANY  0x7F
#define WORK 0x3E
#define WKND 0x41
#define SUN  0x01
#define MON  0x02
#define FRI  0x20

enum { ALWAYS, SUN_UP, SUN_DOWN };

/* from-to: hours, "to" not included. */
static const struct {
    uint8_t from, to, days, sun;
    const char *text;
} REMARKS[] = {
    {0, 4, ANY, ALWAYS, "You said you'd be asleep by now."},
    {0, 4, ANY, ALWAYS, "Nothing good needs doing at this hour."},
    {0, 4, ANY, ALWAYS, "Even I was asleep."},
    {0, 4, ANY, ALWAYS, "Tomorrow you will have opinions about this."},
    {4, 7, ANY, ALWAYS, "Early. Suspiciously early."},
    {4, 7, ANY, ALWAYS, "Five more minutes. I won't tell."},
    {4, 7, ANY, ALWAYS, "Even the coffee is still asleep."},
    {7, 10, WORK, ALWAYS, "Good morning. Allegedly."},
    {7, 10, WORK, ALWAYS, "Coffee first. Then we'll talk."},
    {7, 9, WORK, ALWAYS, "You still have time. Not much, but some."},
    {6, 11, MON, ALWAYS, "It's Monday. Neither of us asked for this."},
    {7, 11, WKND, ALWAYS, "It's the weekend. Why are we up?"},
    {7, 11, WKND, ALWAYS, "Go back to bed. I'll cover for you."},
    {9, 12, WORK, ALWAYS, "Look busy."},
    {9, 12, WORK, ALWAYS, "A fine time to start. Or to plan to start."},
    {11, 13, ANY, ALWAYS, "Lunch is basically now."},
    {11, 14, ANY, ALWAYS, "I'd call that lunchtime. I'm flexible."},
    {13, 16, ANY, ALWAYS, "A short nap would fix this."},
    {13, 15, WORK, ALWAYS, "Nobody does their best work after lunch."},
    {15, 18, WORK, ALWAYS, "Too late to start anything big."},
    {14, 17, WORK, ALWAYS, "Have you tried looking out of the window?"},
    {13, 17, FRI, ALWAYS, "It's Friday. Nobody will notice if you leave."},
    {13, 17, FRI, ALWAYS, "Anything you start now is a Monday problem."},
    {12, 18, WKND, ALWAYS, "Plenty of day left to do nothing with."},
    {17, 20, ANY, ALWAYS, "That's enough for one day."},
    {17, 20, ANY, ALWAYS, "Dinner won't make itself. Sadly."},
    {20, 23, ANY, ALWAYS, "The sofa called. It misses you."},
    {20, 24, ANY, ALWAYS, "One more episode, you said."},
    {22, 24, ANY, ALWAYS, "Bedtime was a nice idea."},
    {22, 24, ANY, ALWAYS, "An early night, you said. I remember."},
    {18, 24, SUN, ALWAYS, "Tomorrow is Monday. Sorry, I had to."},
    {7, 12, ANY, SUN_DOWN, "The sun isn't up yet. Why are we?"},
    {13, 20, ANY, SUN_DOWN, "The sun has gone home. Sensible."},
    {22, 24, ANY, SUN_UP, "Still light out. Very unprofessional of the sun."},
    {0, 4, ANY, SUN_UP, "The sun can't sleep either."},
};

static const char *const GENERAL[] = {
    "Give or take.",
    "Does it really matter?",
    "I could be more exact. I won't be.",
    "Close enough for both of us.",
    "You looked. I answered. We're even.",
    "Time flies. I prefer to sit.",
    "I checked. Well, I glanced.",
    "Ask me again later. Much later.",
};

static const struct {
    uint8_t mon, mday; /* mon: 0 = January */
    const char *text;
} DAYS[] = {
    {0, 1, "New year, same watch."},
    {5, 17, "Happy 17 June! Take the day off. I am."},
    {11, 24, "Merry Christmas! Presents soon. Act surprised."},
    {11, 25, "Have another biscuit. Nobody's counting."},
    {11, 26, "Leftovers count as cooking."},
    {11, 31, "The year is nearly over. We did fine."},
};

/* Asked again within a minute; "Still <time>." is added to these. */
static const char *const AGAIN[] = {
    "You just asked.",
    "Same as before. Relax.",
    "Waiting for something?",
    "It hasn't changed. Neither have I.",
};
static const char *const CHARGING[] = {"Eating. Please hold.", "Mmm. Electricity.", "Do not disturb. Charging."};
/* "%d" is the battery percentage. */
static const char *const HUNGRY[] = {"I'm at %d%%. Not angry, just hungry.",
                                     "%d%% left. I'd like to lie down near a charger."};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define MAX_PICKS 48

void lazy_remark(const lazy_context_t *c, const lazy_time_t *t, uint32_t random, char *out, size_t size)
{
    static const char *last;
    static char still[48];
    const char *pick[MAX_PICKS];
    size_t n = 0;
#define ADD(text) do { if ((text) != last && n < MAX_PICKS) { pick[n++] = (text); } } while (0)

    if (c->battery >= 0 && c->battery <= 15 && !c->charging) {
        for (size_t i = 0; i < COUNT(HUNGRY); i++) {
            ADD(HUNGRY[i]);
        }
    } else if (c->again) {
        snprintf(still, sizeof(still), "Still %s%s%s.", t->line1, t->line2[0] ? " " : "", t->line2);
        ADD(still);
        for (size_t i = 0; i < COUNT(AGAIN); i++) {
            ADD(AGAIN[i]);
        }
    } else {
        for (size_t i = 0; i < COUNT(REMARKS); i++) {
            bool sun_ok = REMARKS[i].sun == ALWAYS || (REMARKS[i].sun == SUN_UP) == c->sun_up;
            if (c->hour >= REMARKS[i].from && c->hour < REMARKS[i].to && (REMARKS[i].days >> c->wday & 1) && sun_ok) {
                ADD(REMARKS[i].text); /* twice: more likely than a general one */
                ADD(REMARKS[i].text);
            }
        }
        for (size_t i = 0; i < COUNT(GENERAL); i++) {
            ADD(GENERAL[i]);
        }
        for (size_t i = 0; i < COUNT(DAYS); i++) {
            if (DAYS[i].mon == c->mon && DAYS[i].mday == c->mday) {
                for (int k = 0; k < 4; k++) {
                    ADD(DAYS[i].text);
                }
            }
        }
        for (size_t i = 0; c->charging && i < COUNT(CHARGING); i++) {
            ADD(CHARGING[i]);
            ADD(CHARGING[i]);
        }
    }
    last = pick[random % n];
    if (last == HUNGRY[0] || last == HUNGRY[1]) {
        snprintf(out, size, last, c->battery);
    } else {
        snprintf(out, size, "%s", last);
    }
}
