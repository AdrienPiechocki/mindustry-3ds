// Schematics on the touch screen, from build mode: copy a rectangle, keep a few on the card, turn one
// and put it down. GPL-3.0.
#define SCHEM_SLOTS 6
#define SCHEM_MAGIC 0x31484353u
enum { SCHEM_OFF, SCHEM_LIST, SCHEM_COPY, SCHEM_PLACE };
static int schem, schemCount, schemAtX, schemAtY, grabX, grabY, grabToX, grabToY;
static bool schemRead, grabbing;
static Schematic schems[SCHEM_SLOTS], held_schem;     // the one being placed is turned on a copy

static void schemPath(char *path, size_t size) { snprintf(path, size, "%s/schematics.bin", saveDir()); }
static void loadSchematics(void) {
    char path[64];
    schemPath(path, sizeof path);
    FILE *f = fopen(path, "rb");
    uint32_t head[3];
    schemCount = 0;
    schemRead = true;
    if (!f) return;
    if (fread(head, sizeof head, 1, f) == 1 && head[0] == SCHEM_MAGIC && head[1] == sizeof(Schematic) && head[2] <= SCHEM_SLOTS)
        for (unsigned i = 0; i < head[2] && fread(&schems[schemCount], sizeof(Schematic), 1, f) == 1; i++) {
            const Schematic *s = &schems[schemCount];
            bool sound = s->count > 0 && s->count <= SCHEMATIC_PARTS;
            for (int k = 0; sound && k < s->count; k++) sound = s->part[k].tool < TOOL_COUNT;
            schemCount += sound;
        }
    fclose(f);
}
static void storeSchematics(void) {
    char path[64];
    schemPath(path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t head[3] = {SCHEM_MAGIC, sizeof(Schematic), schemCount};
    fwrite(head, sizeof head, 1, f);
    fwrite(schems, sizeof(Schematic), schemCount, f);
    fclose(f);
}

static void schemOpen(void) {
    if (!schemRead) loadSchematics();
    schem = SCHEM_LIST;
    grabbing = false;
}

// The stylus, while schematics are up. Returns whether it was meant for them.
static void schemTouch(int px, int py, bool fresh, int camX, int camY) {
    if (schem == SCHEM_LIST) {
        if (!fresh) return;
        if (py >= BAR_Y) { if (px >= 240) schem = SCHEM_OFF; return; }
        int row = (py - 26) / 24;
        if (py < 26 || px < 20 || px >= 300 || row > schemCount) return;
        if (row == 0) { if (schemCount < SCHEM_SLOTS) schem = SCHEM_COPY; }
        else if (px >= 270) {                                             // thrown away
            memmove(&schems[row - 1], &schems[row], (schemCount - row) * sizeof(Schematic));
            schemCount--;
            storeSchematics();
        } else {
            held_schem = schems[row - 1];
            schemAtX = (camX + 160) / TILE - held_schem.w / 2;
            schemAtY = (camY + BAR_Y / 2) / TILE - held_schem.h / 2;
            schem = SCHEM_PLACE;
        }
        return;
    }
    if (py >= BAR_Y) {
        if (!fresh) return;
        if (px >= 240) { schem = SCHEM_LIST; grabbing = false; }
        else if (schem == SCHEM_PLACE && px < 80) gamePaste(&game, &held_schem, schemAtX, schemAtY);
        else if (schem == SCHEM_PLACE && px < 160) gameTurnSchematic(&held_schem);
        return;
    }
    int x = (px + camX) / TILE, y = (py + camY) / TILE;
    if (schem == SCHEM_PLACE) { schemAtX = x - held_schem.w / 2; schemAtY = y - held_schem.h / 2; }
    else if (fresh) { grabbing = true; grabX = grabToX = x; grabY = grabToY = y; }
    else if (grabbing) { grabToX = x; grabToY = y; }
}

static void schemLift(void) {                            // the box is let go: copy what it holds
    if (!grabbing) return;
    grabbing = false;
    if (schemCount < SCHEM_SLOTS && gameCopy(&game, grabX, grabY, grabToX, grabToY, &schems[schemCount])) {
        schemCount++;
        storeSchematics();
        schem = SCHEM_LIST;
    }
}

static void schemDraw(C2D_SpriteSheet sheet, int camX, int camY) {
    if (schem == SCHEM_PLACE)
        for (int i = 0; i < held_schem.count; i++) {
            const Part *p = &held_schem.part[i];
            int x = schemAtX + p->x, y = schemAtY + p->y;
            if (x >= 0 && y >= 0 && x < game.w && y < game.h) drawCursor(sheet, p->tool, x, y, p->dir, camX, camY);
        }
    if (schem == SCHEM_COPY && grabbing) {
        int x0 = grabX < grabToX ? grabX : grabToX, y0 = grabY < grabToY ? grabY : grabToY;
        float x = x0 * TILE - camX, y = y0 * TILE - camY;
        float w = (abs(grabToX - grabX) + 1) * TILE, h = (abs(grabToY - grabY) + 1) * TILE;
        C2D_DrawRectSolid(x, y, 0.9f, w, h, C2D_Color32(120, 220, 120, 50));
        frameRect(x, y, w, h, C2D_Color32(120, 220, 120, 220));
    }
    C2D_DrawRectSolid(0, BAR_Y, 0.5f, 320, 240 - BAR_Y, C2D_Color32(14, 14, 16, 255));
    if (schem == SCHEM_PLACE) {
        pane(2, BAR_Y + 2, 76, 32);
        text(14, BAR_Y + 11, 0.4f, ACCENT, L("Place", "Poser"));
        pane(82, BAR_Y + 2, 76, 32);
        text(94, BAR_Y + 11, 0.4f, WHITE, L("Turn", "Tourner"));
    } else if (schem == SCHEM_COPY)
        text(8, BAR_Y + 11, 0.4f, ACCENT, L("Drag over what to copy", "Encadre ce qu'il faut copier"));
    pane(240, BAR_Y + 2, 76, 32);
    text(252, BAR_Y + 11, 0.4f, WHITE, L("Back", "Retour"));
    if (schem != SCHEM_LIST) return;

    pane(16, 20, 288, 8 + 24 * (SCHEM_SLOTS + 1));
    text(26, 30, 0.45f, schemCount < SCHEM_SLOTS ? ACCENT : GRAY,
         schemCount < SCHEM_SLOTS ? L("+ Copy an area", "+ Copier une zone") : L("Full: delete one first", "Plein : supprimes-en un"));
    for (int i = 0; i < schemCount; i++) {
        const Schematic *s = &schems[i];
        float y = 26 + 24 * (i + 1);
        char line[40];
        snprintf(line, sizeof line, "%d  %dx%d  (%d)", i + 1, s->w, s->h, s->count);
        text(26, y + 4, 0.42f, WHITE, line);
        for (int k = 0; k < s->count && k < 6; k++) blockThumb(sheet, s->part[k].tool, 140 + 20 * k, y + 11, 18);
        text(280, y + 4, 0.5f, C2D_Color32(240, 90, 90, 255), "X");
    }
}
