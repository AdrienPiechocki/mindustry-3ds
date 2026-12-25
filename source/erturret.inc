// Erekir's heavier turrets, all driven by one table. Included by combat.inc. GPL-3.0.
// progress gathers towards the next shot, slower when power or heat fall short; held[0] shows a beam.
static void launch(Game *g, int kind, float x, float y, float angle, float tx, float ty);

static void tickErekirTurret(Game *g, Defense *t, int kind) {
    const ErTurret *e = erTurret(kind);
    int at = t->y * g->w + t->x, who = (int)(t - g->defenses);
    float cx = t->x + e->size * 0.5f, cy = t->y + 1 - e->size * 0.5f;
    if (t->held[0]) t->held[0]--;

    // what is loaded, and whether it can work at all
    int shell = -1;
    if (e->liquid_ammo) {
        for (int i = 0; i < e->ammos; i++)
            if (g->fluid[at] == e->ammo[i].item && g->liquid[at] >= e->use) shell = i;
    } else if (!e->ammo[0].item) shell = 0;
    else
        for (int i = 0; i < e->ammos; i++)
            if (t->item == e->ammo[i].item && t->ammo >= e->per_shot) shell = i;
    if (shell < 0) return;
    if (!e->liquid_ammo && e->fluid && (g->fluid[at] != e->fluid || g->liquid[at] < e->use)) return;
    float rate = e->power > 0 ? t->item / 1000.0f : 1;
    if (e->heat) {
        float share = t->queued[1] / (float)e->heat;
        rate *= share > 3 ? 3 : share;
    }
    if (rate <= 0) return;
    const AmmoDef *a = &e->ammo[shell];
    int reload = e->beam ? 5 : a->reload;
    if (t->progress < reload) t->progress += rate;
    if (t->progress < reload && !e->beam && e->reload > 60) return;      // slow ones look when they are ready

    float range = e->range + a->range;
    Unit *u = closest(g, cx, cy, range, e->air, e->ground), building;
    if (!u && e->ground && nearestFoe(g, who, cx, cy, range, &building)) u = &building;
    if (!u) return;
    float away = hypotf(u->x - cx, u->y - cy), lead = a->speed > 0 ? away / a->speed : 0;
    float ax = u->x + u->vx * lead, ay = u->y + u->vy * lead;
    bool aimed = aim(&t->angle, atan2f(ay - cy, ax - cx), turretOf(kind));
    if (e->fluid || e->liquid_ammo) g->liquid[at] -= e->use;
    if (!aimed || t->progress < reload) return;
    t->progress = 0;
    t->angle = atan2f(ay - cy, ax - cx);                   // within its cone: the shot goes to the mark

    if (e->beam) {                                          // everything along the line
        for (int i = 0; i < g->unitCount; i++)
            if ((unitFlies(g->units[i].type) ? e->air : e->ground) && onLine(&g->units[i], cx, cy, t->angle, range, 0.9f) >= 0)
                hurtUnit(&g->units[i], a->damage);
        for (int i = g->foeCount - 1; e->ground && i >= 0; i--) {
            Unit mid = {.x = g->foes[i].x + g->foes[i].size * 0.5f, .y = g->foes[i].y + 1 - g->foes[i].size * 0.5f};
            if (onLine(&mid, cx, cy, t->angle, range, 0.5f + g->foes[i].size * 0.5f) >= 0) hurtFoe(g, i, a->damage);
        }
        unitsGone(g);
        t->held[0] = 8;
        return;
    }
    const FoeTurret *turn = turretOf(kind);
    if (kind == CELL_SCATHE) {                              // a missile of its own
        launch(g, shell, cx, cy, t->angle, ax, ay);
        t->ammo -= e->per_shot;
        sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
        return;
    }
    float aim_at = hypotf(ax - cx, ay - cy);
    for (int n = 0; n < e->shots; n++) {
        float angle = t->angle + (e->shots > 1 ? (n - (e->shots - 1) * 0.5f) * 0.05f : 0) + scatterBy(g, turn->spread);
        int before = g->bulletCount;
        shoot(g, cx, cy, cx + cosf(angle) * aim_at, cy + sinf(angle) * aim_at, a->speed, a->damage, -1, false, false);
        if (g->bulletCount == before) break;
        Bullet *b = &g->bullets[before];
        b->ttl = (int)((e->splash[shell] > 0 ? aim_at : range) / a->speed) + 1;
        b->splash = e->splash[shell]; b->radius = a->radius;
        b->frags = e->frags[shell]; b->fragDamage = e->frag[shell];
        b->pierce = e->pierce[shell] - 1;
    }
    if (a->item && !e->liquid_ammo) t->ammo -= e->per_shot;
    sound(g, TURRET_SOUND[turn - FOE_TURRETS], cx, cy);
}
