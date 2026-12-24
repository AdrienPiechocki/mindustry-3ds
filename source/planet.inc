// The campaign map: Serpulo, turned with the stylus. Included by main.c. GPL-3.0.
#define PLANET_CX 160
#define PLANET_CY 104
#define UNIT (1.0f / 16000)

enum { PLANET_NONE, PLANET_PLAY, PLANET_TREE, PLANET_BACK, PLANET_TUTORIAL };

static float viewLon, viewLat, viewRadius = 135;
static int picked;                           // the chosen sector
#define ON_PLANET(i) (SECTORS[i].planet == SECTORS[picked].planet)   // one globe shows one planet
static bool gliding;                         // the globe is turning towards it
static bool tutorialArmed;                   // replaying over a saved game asks twice
static float axisX[3], axisY[3], axisZ[3];   // screen right, up, and towards the player

static void sectorStatus(int i, char *status, size_t size) {
    const char *kind = SECTORS[i].attack ? L("Attack", "Attaque") : L("Survival", "Survie");
    if (bitHas(&progress.contested, i)) { snprintf(status, size, "%s", L("Under attack!", "Attaqué !")); return; }
    if (!unlocked(i)) {                                  // name the first thing still missing
        Bits after = SECTORS[i].after, blocks = SECTORS[i].blocks;
        bool sector = false;
        for (int k = 0; k < TOOL_WORDS; k++) {
            after.word[k] &= ~progress.captured.word[k];
            blocks.word[k] &= ~progress.researched.word[k];
            sector = sector || after.word[k];
        }
        int n = 0;
        while (n < (sector ? SECTOR_COUNT : TOOL_COUNT) - 1 && !bitHas(sector ? &after : &blocks, n)) n++;
        snprintf(status, size, "%s · %s : %s", kind, sector ? L("capture", "capturer") : L("research", "rechercher"),
                 sector ? PLANET_TEXT[settings.french][n].name : BLOCK_NAMES[settings.french][n]);
    } else snprintf(status, size, "%s · %s", kind, hasSave(i) ? L("game in progress", "partie en cours")
                    : bitHas(&progress.captured, i) ? L("captured", "capturé") : L("available", "disponible"));
}

// A sector is discovered once those it is reached from are captured.
static bool discovered(int i) {
    if (unlocked(i) || bitHas(&progress.captured, i)) return true;
    for (int k = 0; k < TOOL_WORDS; k++) if (SECTORS[i].after.word[k] & ~progress.captured.word[k]) return false;
    return true;
}

static void sectorAngles(int i, float *lon, float *lat) {
    const short *v = PLANET_SECTOR[i].v;
    *lon = atan2f(v[0], v[2]);
    *lat = asinf(v[1] / hypotf(hypotf(v[0], v[1]), v[2]));
}

static void pickSector(int i) {
    picked = i;
    gliding = true;
    tutorialArmed = false;
}

// Start in front of the first sector still to take.
static void openPlanet(void) {
    int target = 0;
    for (int k = SECTOR_COUNT - 1; k >= 0; k--) {
        int i = SECTOR_ORDER[k];
        if (unlocked(i) && !(bitHas(&progress.captured, i))) target = i;
    }
    for (int i = 0; i < SECTOR_COUNT; i++) if (bitHas(&progress.contested, i)) target = i;
    pickSector(target);
    gliding = false;
    sectorAngles(target, &viewLon, &viewLat);
}

static void aimPlanet(void) {
    float cl = cosf(viewLat), sl = sinf(viewLat), co = cosf(viewLon), so = sinf(viewLon);
    axisZ[0] = cl * so; axisZ[1] = sl; axisZ[2] = cl * co;
    axisX[0] = co; axisX[1] = 0; axisX[2] = -so;
    axisY[0] = -sl * so; axisY[1] = cl; axisY[2] = -sl * co;
}

// Screen place of a planet vector; returns how much it faces the player (-1..1).
static float project(const short *v, float *x, float *y) {
    float px = v[0] * UNIT, py = v[1] * UNIT, pz = v[2] * UNIT;
    *x = PLANET_CX + (px * axisX[0] + py * axisX[1] + pz * axisX[2]) * viewRadius;
    *y = PLANET_CY - (px * axisY[0] + py * axisY[1] + pz * axisY[2]) * viewRadius;
    return px * axisZ[0] + py * axisZ[1] + pz * axisZ[2];
}

static int planetInput(u32 down, u32 held) {
    static int touchX, touchY, lastX, lastY;
    static bool dragging, moved;
    circlePosition pad;
    hidCircleRead(&pad);
    if (abs(pad.dx) > 25 || abs(pad.dy) > 25) {
        viewLon += pad.dx / 4200.0f * (135 / viewRadius);
        viewLat += pad.dy / 4200.0f * (135 / viewRadius);
        gliding = false;
    }
    if (held & KEY_L) viewRadius = clampf(viewRadius / 1.02f, 90, 260);
    if (held & KEY_R) viewRadius = clampf(viewRadius * 1.02f, 90, 260);
    if (down & (KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN)) {     // through the sectors, in order
        int at = 0, way = down & (KEY_DRIGHT | KEY_DDOWN) ? 1 : SECTOR_COUNT - 1;
        while (SECTOR_ORDER[at] != picked) at++;
        do at = (at + way) % SECTOR_COUNT; while (!ON_PLANET(SECTOR_ORDER[at]) || !discovered(SECTOR_ORDER[at]));
        pickSector(SECTOR_ORDER[at]);
    }

    int action = PLANET_NONE;
    if (down & KEY_A) action = PLANET_PLAY;
    if (down & KEY_Y)                                    // the other planet's first sector
        for (int k = SECTOR_COUNT - 1; k >= 0; k--)
            if (SECTORS[SECTOR_ORDER[k]].planet != SECTORS[picked].planet) {
                int other = SECTORS[SECTOR_ORDER[k]].planet, first = 0;
                while (SECTORS[SECTOR_ORDER[first]].planet != other) first++;
                pickSector(SECTOR_ORDER[first]);
                break;
            }
    touchPosition t;
    if (held & KEY_TOUCH) hidTouchRead(&t);
    if ((down & KEY_TOUCH) && t.px >= 242 && t.py < 26) {
        for (int k = 0; k < SECTOR_COUNT; k++)
            if (SECTORS[SECTOR_ORDER[k]].planet != SECTORS[picked].planet) { pickSector(SECTOR_ORDER[k]); break; }
    } else if ((down & KEY_TOUCH) && t.py >= 208) {
        if (t.px < 78) action = PLANET_BACK;
        else if (t.px < 156) action = PLANET_TREE;
        else if (t.px < 234) { if (picked < 2 && unlocked(picked) && !(bitHas(&progress.contested, picked))) action = PLANET_TUTORIAL; }
        else action = PLANET_PLAY;
    } else if (down & KEY_TOUCH) {
        dragging = true;
        moved = false;
        touchX = lastX = t.px;
        touchY = lastY = t.py;
    } else if (dragging && (held & KEY_TOUCH)) {
        if (abs(t.px - touchX) > 5 || abs(t.py - touchY) > 5) moved = true;
        if (moved) {
            viewLon -= (t.px - lastX) / viewRadius;
            viewLat += (t.py - lastY) / viewRadius;
            gliding = false;
        }
        lastX = t.px;
        lastY = t.py;
    } else if (dragging) {                               // lifted without moving: a tap
        dragging = false;
        if (!moved) {
            aimPlanet();
            int best = -1;
            float closest = 24;
            for (int i = 0; i < SECTOR_COUNT; i++) {
                float x, y, facing = project(PLANET_SECTOR[i].v, &x, &y);
                if (ON_PLANET(i) && discovered(i) && facing > 0.25f && hypotf(x - lastX, y - lastY) < closest) { closest = hypotf(x - lastX, y - lastY); best = i; }
            }
            if (best == picked) action = PLANET_PLAY;
            else if (best >= 0) pickSector(best);
        }
    }
    viewLat = clampf(viewLat, -1.35f, 1.35f);
    if (gliding) {
        float lon, lat;
        sectorAngles(picked, &lon, &lat);
        float turn = remainderf(lon - viewLon, 6.2831853f);
        viewLon += turn * 0.18f;
        viewLat += (lat - viewLat) * 0.18f;
        if (fabsf(turn) < 0.01f && fabsf(lat - viewLat) < 0.01f) gliding = false;
    }
    if (action == PLANET_PLAY && !unlocked(picked)) action = PLANET_NONE;
    if (action == PLANET_TUTORIAL && hasSave(picked) && !tutorialArmed) {
        tutorialArmed = true;
        action = PLANET_NONE;
    }
    return action;
}

static void planetButton(int x, const char *label, bool active) {
    pane(x, 208, 74, 30);
    if (active) frameRect(x, 208, 74, 30, ACCENT);
    text(x + 10, 215, 0.45f, active ? ACCENT : GRAY, label);
}

static void drawPlanet(void) {
    static float cx[PLANET_CORNERS], cy[PLANET_CORNERS];
    aimPlanet();
    for (int i = 0; i < 70; i++)                         // stars
        C2D_DrawRectSolid((i * 137 + 29) % 320, (i * 89 + 11) % 206, 0.1f, 1 + !(i % 9), 1 + !(i % 9),
                          C2D_Color32(120, 120, 140, 255));
    C2D_DrawCircleSolid(PLANET_CX, PLANET_CY, 0.2f, viewRadius * 1.07f, C2D_Color32(120, 80, 160, 60));
    for (int i = 0; i < PLANET_CORNERS; i++) project(PLANET_CORNER[i], &cx[i], &cy[i]);
    // light from the upper left, fixed to the screen
    float lx = -0.45f * axisX[0] + 0.45f * axisY[0] + 0.77f * axisZ[0];
    float ly = -0.45f * axisX[1] + 0.45f * axisY[1] + 0.77f * axisZ[1];
    float lz = -0.45f * axisX[2] + 0.45f * axisY[2] + 0.77f * axisZ[2];
    for (int i = 0; i < PLANET_TILES; i++) {
        const PlanetTile *p = &PLANET_TILE[i];
        float x = p->v[0] * UNIT, y = p->v[1] * UNIT, z = p->v[2] * UNIT;
        if (x * axisZ[0] + y * axisZ[1] + z * axisZ[2] < 0.02f) continue;
        float lit = 0.35f + 0.75f * clampf(x * lx + y * ly + z * lz, 0, 1);
        u32 color = C2D_Color32(clampf(p->rgb[0] * lit, 0, 255), clampf(p->rgb[1] * lit, 0, 255),
                                clampf(p->rgb[2] * lit, 0, 255), 255);
        int a = p->corner[0];
        for (int k = 1; k + 1 < p->n; k++) {
            int b = p->corner[k], c = p->corner[k + 1];
            C2D_DrawTriangle(cx[a], cy[a], color, cx[b], cy[b], color, cx[c], cy[c], color, 0.3f);
        }
    }
    // the way from a sector to the ones it opens
    for (int i = 0; i < SECTOR_COUNT; i++)
        for (int parent = 0; parent < SECTOR_COUNT; parent++) {
            if (!ON_PLANET(i) || !bitHas(&SECTORS[i].after, parent) || !discovered(i)) continue;
            float px = 0, py = 0, x, y;
            bool drawn = false;
            for (int step = 0; step <= 8; step++) {
                short v[3];
                for (int k = 0; k < 3; k++) v[k] = PLANET_SECTOR[parent].v[k]
                    + (PLANET_SECTOR[i].v[k] - PLANET_SECTOR[parent].v[k]) * step / 8;
                float len = hypotf(hypotf(v[0], v[1]), v[2]);
                for (int k = 0; k < 3; k++) v[k] *= 16800 / len;
                bool front = project(v, &x, &y) > 0.1f;
                u32 color = bitHas(&progress.captured, parent) ? C2D_Color32(255, 211, 127, 150) : C2D_Color32(200, 200, 200, 80);
                if (front && drawn) C2D_DrawLine(px, py, color, x, y, color, 1, 0.4f);
                px = x; py = y; drawn = front;
            }
        }
    for (int i = 0; i < SECTOR_COUNT; i++) {
        const PlanetSector *s = &PLANET_SECTOR[i];
        float x, y;
        if (!ON_PLANET(i) || !discovered(i) || project(s->v, &x, &y) < 0.2f) continue;
        bool open = unlocked(i), taken = bitHas(&progress.captured, i);
        u32 color = taken ? C2D_Color32(255, 211, 127, 255) : !open ? C2D_Color32(110, 110, 110, 255)
                  : SECTORS[i].attack ? C2D_Color32(240, 80, 80, 255) : C2D_Color32(255, 255, 255, 255);
        static int blink;
        if (bitHas(&progress.contested, i)) color = (blink++ / 20) & 1 ? C2D_Color32(255, 40, 40, 255) : C2D_Color32(255, 160, 60, 255);
        float thick = i == picked || bitHas(&progress.contested, i) ? 3 : 1, px, py, qx, qy;
        for (int k = 0; k < s->n; k++) {
            project(s->corner[k], &px, &py);
            project(s->corner[(k + 1) % s->n], &qx, &qy);
            C2D_DrawLine(px, py, color, qx, qy, color, thick, 0.5f);
        }
        C2D_DrawCircleSolid(x, y, 0.6f, 4, C2D_Color32(0, 0, 0, 200));
        C2D_DrawCircleSolid(x, y, 0.6f, hasSave(i) ? 3 : 2, color);
    }
    float sx, sy;
    if (project(PLANET_SECTOR[picked].v, &sx, &sy) > 0.2f) {          // the chosen one stands out
        const PlanetSector *s = &PLANET_SECTOR[picked];
        for (int k = 0; k < s->n; k++) {
            float px, py, qx, qy;
            project(s->corner[k], &px, &py);
            project(s->corner[(k + 1) % s->n], &qx, &qy);
            C2D_DrawLine(px, py, ACCENT, qx, qy, ACCENT, 4, 0.7f);
        }
        C2D_DrawCircleSolid(sx, sy, 0.7f, 5, ACCENT);
    }
    pane(242, 2, 74, 24);
    text(250, 7, 0.45f, GRAY, SECTORS[picked].planet ? "Serpulo >" : "Erekir >");
    planetButton(2, L("Back", "Retour"), false);
    planetButton(82, L("Tree", "Arbre"), false);
    if (picked < 2 && unlocked(picked) && !(bitHas(&progress.contested, picked)))
        planetButton(162, tutorialArmed ? L("Sure?", "Écraser ?") : L("Tutorial", "Tutoriel"), tutorialArmed);
    planetButton(242, bitHas(&progress.contested, picked) ? L("Defend", "Défendre") : L("Play", "Jouer"), unlocked(picked));
}

// The top screen tells about the chosen sector.
static void drawSectorInfo(void) {
    static C2D_SpriteSheet preview;
    static int shown = -1;
    if (shown != picked) {
        char path[64];
        if (preview) C2D_SpriteSheetFree(preview);
        snprintf(path, sizeof path, "romfs:/gfx/minimap%d.t3x", picked);
        preview = C2D_SpriteSheetLoad(path);
        shown = picked;
    }
    text(12, 8, 0.7f, ACCENT, PLANET_TEXT[settings.french][picked].name);
    char status[96];
    sectorStatus(picked, status, sizeof status);
    char *missing = strchr(status, ':');                 // the second half gets its own line
    char *middle = strstr(status, " · ");
    if (missing && middle) {
        *middle = 0;
        text(12, 36, 0.45f, WHITE, status);
        text(12, 52, 0.45f, C2D_Color32(240, 120, 120, 255), middle + strlen(" · "));
    } else text(12, 36, 0.45f, WHITE, status);
    char waves[48];
    if (!SECTORS[picked].attack) {
        snprintf(waves, sizeof waves, L("Survive %d waves", "Tenir %d vagues"), SECTORS[picked].lastWave);
        text(12, 70, 0.42f, GRAY, waves);
    } else text(12, 70, 0.42f, GRAY, L("Destroy the enemy cores", "Détruire les noyaux ennemis"));
    pane(288, 8, 104, 104);
    if (preview) {
        C2D_Image image = C2D_SpriteSheetGetImage(preview, 0);
        float w = image.subtex->width, h = image.subtex->height, scale = 100 / (w > h ? w : h);
        C2D_DrawImageAt(image, 340 - w * scale / 2, 60 - h * scale / 2, 0.6f, NULL, scale, scale);
    }
    text(12, 118, 0.42f, WHITE, PLANET_TEXT[settings.french][picked].text);
    text(12, 224, 0.36f, GRAY, L("Drag: turn · D-pad: sector · L/R: zoom · A: play", "Glisser : tourner · croix : secteur · L/R : zoom · A : jouer"));
}
