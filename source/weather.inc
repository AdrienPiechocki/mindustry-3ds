// The weather of Serpulo's sectors, as their maps schedule it: rain, snow, sandstorms, spore storms and
// fog, with what the game has them do to your blocks and the units of both sides. GPL-3.0.
static const struct { float light, water; int ticks; } SKY[WEATHER_KINDS] = {
    {0, 0, 0}, {-0.2f, 0.2f, 36000}, {-0.15f, 0, 36000}, {-0.1f, -0.1f, 25200}, {-0.15f, 0, 25200}, {-0.3f, 0.05f, 54000}};

// The weathers falling now, a bit for each kind.
int gameWeather(const Game *g) {
    int now = 0;
    for (int i = 0; i < WEATHER_ENTRIES; i++) {
        const WeatherEntry *e = &WEATHER[g->sector][i];
        if (e->kind && (e->always || g->weatherLeft[i] > 0)) now |= 1 << e->kind;
    }
    return now;
}

// Solar panels get less light under clouds; water extractors more water in the rain.
static float skyLight(const Game *g) {
    float light = 1;
    int now = gameWeather(g);
    for (int k = 1; k < WEATHER_KINDS; k++) if (now >> k & 1) light += SKY[k].light;
    return light > 0 ? light : 0;
}
static float skyWater(const Game *g) {
    float water = 1;
    int now = gameWeather(g);
    for (int k = 1; k < WEATHER_KINDS; k++) if (now >> k & 1) water += SKY[k].water;
    return water;
}

// What the weather does to a unit: wet or slowed by spores, the fire put out, and the wind's push.
static void weatherOn(Game *g, Unit *u) {
    int now = g->sky;
    if (now & 1 << WEATHER_RAIN) u->burn = 0;
    u->slowed = now & 1 << WEATHER_SPORES ? 80 : now & 1 << WEATHER_RAIN ? 94 : 0;
    if (now & (1 << WEATHER_SAND | 1 << WEATHER_SPORES)) {
        float hit = UNIT_HIT[u->type], push = 0.1f / (hit * hit * 3.14159f) * (0.7f / 0.3f) / 8;
        u->x += cosf(g->wind) * push;
        u->y += sinf(g->wind) * push;
    }
}

static void tickWeather(Game *g) {
    for (int i = 0; i < WEATHER_ENTRIES; i++) {
        const WeatherEntry *e = &WEATHER[g->sector][i];
        if (!e->kind || e->always) continue;
        if (g->weatherLeft[i] > 0) g->weatherLeft[i]--;
        if (--g->weatherWait[i] > 0 || g->weatherLeft[i] > 0) continue;
        g->weatherLeft[i] = e->minLast + (int)((scatterBy(g, 0.5f) + 0.5f) * (e->maxLast - e->minLast));
        g->weatherWait[i] = g->weatherLeft[i] + e->minWait + (int)((scatterBy(g, 0.5f) + 0.5f) * (e->maxWait - e->minWait));
        g->wind = scatterBy(g, 3.14159f);
    }
    g->sky = gameWeather(g);
}

static void resetWeather(Game *g) {
    for (int i = 0; i < WEATHER_ENTRIES; i++) {
        g->weatherWait[i] = WEATHER[g->sector][i].first;
        g->weatherLeft[i] = 0;
    }
}
