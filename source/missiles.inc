// Scathe's missiles, as in the game: they speed up, home on what is near their mark, can be shot down by
// the enemy's turrets, and the surge ones split into small ones. Included by combat.inc. GPL-3.0.

static const struct {
    float speed, hp, splash, radius, turn, fragSplash, fragRadius;
    int life, frags, accel;
} MISSILE[4] = {
    {0.575f, 240, 1000, 8.125f, 0.0044f, 100, 5, 330, 7, 50},        // carbide
    {0.3125f, 500, 320, 15, 0.0035f, 120, 7, 586, 7, 50},            // phase
    {0.55f, 300, 1800, 5, 0.0044f, 0, 0, 84, 5, 30},                 // surge: five small missiles
    {0.6f, 50, 180, 4.375f, 0.0244f, 0, 0, 222, 0, 0},               // one of them
};
#define MISSILE_BUILDING 0.1f        // little of the blast reaches buildings
#define MISSILE_FRAG 32.0f

static void unitsGone(Game *g);
static void flash(Game *g, float x, float y, float tx, float ty);

static void launch(Game *g, int kind, float x, float y, float angle, float tx, float ty) {
    for (int i = 0; i < MAX_MISSILES; i++) {
        if (g->missiles[i].life) continue;
        g->missiles[i] = (Missile){.x = x, .y = y, .angle = angle, .tx = tx, .ty = ty,
                                   .hp = MISSILE[kind].hp, .kind = kind, .life = MISSILE[kind].life};
        return;
    }
}

// A round of damage to everything near a point.
static void missileBurst(Game *g, float x, float y, float radius, float damage) {
    for (int i = 0; i < g->unitCount; i++)
        if (hypotf(g->units[i].x - x, g->units[i].y - y) <= radius) hurtUnit(&g->units[i], damage);
    blastFoes(g, x, y, radius, damage * MISSILE_BUILDING);
}

static void explodeMissile(Game *g, Missile *m) {
    int kind = m->kind;
    m->life = 0;
    sound(g, SND_EXPLOSION_CORE, m->x, m->y);
    missileBurst(g, m->x, m->y, MISSILE[kind].radius, MISSILE[kind].splash);
    for (int k = 0; k < MISSILE[kind].frags; k++) {
        float angle = k * 6.2832f / MISSILE[kind].frags + scatterBy(g, 0.4f);
        if (kind == 2) {                                     // surge: they hunt on their own
            launch(g, 3, m->x, m->y, angle, m->x + cosf(angle) * 6, m->y + sinf(angle) * 6);
        } else {
            float away = 1 + fabsf(scatterBy(g, 8.8f));
            float fx = m->x + cosf(angle) * away, fy = m->y + sinf(angle) * away;
            for (int i = 0; i < g->unitCount; i++)
                if (hypotf(g->units[i].x - fx, g->units[i].y - fy) < 0.6f) hurtUnit(&g->units[i], MISSILE_FRAG);
            missileBurst(g, fx, fy, MISSILE[kind].fragRadius, MISSILE[kind].fragSplash);
        }
    }
    unitsGone(g);
}

// The enemy's turrets that reach the air take a shot at it when they are free.
static void intercepted(Game *g, Missile *m) {
    for (int n = 0; n < busyCount && m->hp > 0; n++) {
        int i = busy[n];
        if (i >= g->foeCount) continue;
        Foe *f = &g->foes[i];
        if (f->type < FOE_TURRET || f->reload > 0 || gameFoeStarved(g, i)) continue;
        const FoeTurret *t = &FOE_TURRETS[f->type - FOE_TURRET];
        float cx = f->x + f->size * 0.5f, cy = f->y + 1 - f->size * 0.5f;
        if (!t->air || hypotf(m->x - cx, m->y - cy) > t->range) continue;
        m->hp -= t->damage;
        f->reload = t->reload;
        f->angle = atan2f(m->y - cy, m->x - cx);
        flash(g, cx, cy, m->x, m->y);
    }
}

static void tickMissiles(Game *g) {
    for (int i = 0; i < MAX_MISSILES; i++) {
        Missile *m = &g->missiles[i];
        if (!m->life) continue;
        float tx = m->tx, ty = m->ty, near = 5;
        for (int k = 0; k < g->unitCount; k++) {             // what is now closest to the mark
            float d = hypotf(g->units[k].x - m->tx, g->units[k].y - m->ty);
            if (d < near) { near = d; tx = g->units[k].x; ty = g->units[k].y; }
        }
        int age = MISSILE[m->kind].life - m->life;
        float speed = MISSILE[m->kind].speed;
        if (age < MISSILE[m->kind].accel) speed *= (age + 1.0f) / MISSILE[m->kind].accel;
        if (age >= 10) {
            float turn = atan2f(ty - m->y, tx - m->x) - m->angle, most = MISSILE[m->kind].turn * (age < 60 ? 3 : 8);
            while (turn > 3.14159f) turn -= 6.28319f;
            while (turn < -3.14159f) turn += 6.28319f;
            m->angle += turn > most ? most : turn < -most ? -most : turn;
        }
        if (hypotf(tx - m->x, ty - m->y) <= speed + 0.3f) { m->x = tx; m->y = ty; explodeMissile(g, m); continue; }
        m->x += cosf(m->angle) * speed;
        m->y += sinf(m->angle) * speed;
        intercepted(g, m);
        if (m->hp <= 0) explodeMissile(g, m);
        else if (!--m->life) explodeMissile(g, m);
    }
}
