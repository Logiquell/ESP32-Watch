#include "daylight.h"

#include <math.h>
#include <stdlib.h>
#include "sdkconfig.h"
#include "sun.h"

/* Minutes that local time is ahead of UTC. */
static int utc_offset_min(const struct tm *local)
{
    struct tm l = *local, u;
    time_t t = mktime(&l);
    gmtime_r(&t, &u);
    int d = (l.tm_hour - u.tm_hour) * 60 + l.tm_min - u.tm_min;
    if (l.tm_yday != u.tm_yday) {
        bool ahead = l.tm_year != u.tm_year ? l.tm_year > u.tm_year : l.tm_yday > u.tm_yday;
        d += ahead ? 1440 : -1440;
    }
    return d;
}

void daylight_today(const struct tm *local, int *noon, float *decl)
{
    sun_day_t sun = sun_day(local->tm_year + 1900, local->tm_yday, DAYLIGHT_LON);
    *noon = (int)lroundf(sun.noon_utc) + utc_offset_min(local);
    *decl = sun.decl;
}

bool daylight_sun_is_up(const struct tm *local)
{
    int noon;
    float decl;
    daylight_today(local, &noon, &decl);
    /* Minutes from the nearest solar noon, so a sunset after midnight works too. */
    int d = abs((local->tm_hour * 60 + local->tm_min - noon + 2160) % 1440 - 720);
    return d < sun_half_span(decl, DAYLIGHT_LAT, SUN_ALT_DAY);
}
