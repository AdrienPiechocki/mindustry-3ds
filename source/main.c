// Mindustry 3DS - port of Ground Zero: drone, mining, building, turrets, waves.
// Data and sprites come from Mindustry by Anuken, GPL-3.0. This code is GPL-3.0 too.
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "game.h"
#include "audio.h"
#include "sfx.h"
#include "unpack.h"
#include "sprites.h"

#include "sector_text.h"
#define SAVE_DIR "sdmc:/3ds/mindustry-3ds"
#include "settings.inc"
#include "planet_gen.h"
static char toast[96];
static int toastTime;
#define TILE 16
#define SCREEN_W 400
#define SCREEN_H 240
#define MARGIN 4              // tiles drawn off screen so large blocks do not pop
#define MAP_X 4               // minimap on the bottom screen
#define MAP_Y 98
#define MAP_SIZE 140
#define PANEL_X 148           // block menu, right part of the bottom screen
#define GRID_Y 88
#define CELL 28
#define CAT_X (PANEL_X + 4 * CELL + 2)

static Game game;
static uint8_t tileData[MAX_SIDE * MAX_SIDE];
static C2D_TextBuf textBuf;
static C2D_Font font;
static int viewW = 400;       // width of the screen showing the map: top 400, bottom 320

static u16 mapW, mapH, coreX, coreY, spawnCount, spawns[MAX_SPAWNS][2];
static s16 *layers[3];
static u8 *ranks;                       // each floor's rank: it spills onto the floors of a lower one
static s16 (*edges)[8];                 // by rank from 1: the border sprites, by where it lies
static int edgeRanks;

static void loadEdges(void) {
    FILE *f = fopen("romfs:/edges.bin", "rb");
    u16 count = 0;
    if (f && fread(&count, sizeof count, 1, f) == 1 && (edges = malloc(count * sizeof *edges))
        && fread(edges, sizeof *edges, count, f) == count) edgeRanks = count;
    if (f) fclose(f);
}

static const char *failed = "";      // what could not be loaded, for the red screen

static bool loadMap(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { failed = "map file"; return false; }
    u16 head[5];
    bool ok = fread(head, sizeof(u16), 5, f) == 5 && fread(spawns, sizeof spawns, 1, f) == 1;
    mapW = head[0]; mapH = head[1]; coreX = head[2]; coreY = head[3]; spawnCount = head[4];
    ok = ok && mapW <= MAX_SIDE && mapH <= MAX_SIDE && spawnCount <= MAX_SPAWNS;
    size_t n = (size_t)mapW * mapH;
    free(layers[0]);                                 // the three layers and the ranks are one block
    s16 *all = ok ? malloc(3 * n * sizeof(s16) + n) : NULL;
    for (int l = 0; l < 3; l++) layers[l] = all ? all + l * n : NULL;
    ranks = all ? (u8 *)(all + 3 * n) : NULL;
    ok = all && unpack(f, all, 3 * n * sizeof(s16) + n);
    if (!ok) failed = all ? "map data" : "map memory";
    fclose(f);
    return ok;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static u32 liquidColor(int fluid, u8 alpha) {
    return fluid == FLUID_HYDROGEN ? C2D_Color32(158, 171, 247, alpha)
         : fluid == FLUID_OZONE ? C2D_Color32(252, 129, 244, alpha) : fluid == FLUID_CYANOGEN ? C2D_Color32(137, 232, 182, alpha)
         : fluid == FLUID_NITROGEN ? C2D_Color32(239, 227, 255, alpha) : fluid == FLUID_ARKYCITE ? C2D_Color32(132, 169, 75, alpha)
         : fluid == FLUID_OIL ? C2D_Color32(49, 49, 49, alpha) : fluid == FLUID_SLAG ? C2D_Color32(255, 162, 93, alpha)
         : fluid == FLUID_CRYO ? C2D_Color32(110, 205, 236, alpha) : C2D_Color32(89, 122, 232, alpha);
}

// The sprites fill two textures: the one passed around, and this one.
static C2D_SpriteSheet sheet2;
static C2D_Image atlasImage(C2D_SpriteSheet sheet, int id) {
    return id < ATLAS_SPLIT ? C2D_SpriteSheetGetImage(sheet, id) : C2D_SpriteSheetGetImage(sheet2, id - ATLAS_SPLIT);
}

// The borders of the higher floors around a tile, the lowest first as the game layers them.
static void drawEdges(C2D_SpriteSheet sheet, int x, int y, int camX, int camY) {
    int own = ranks[y * mapW + x], count = 0, rank[8], side[8], k = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            int at = k++, nx = x + dx, ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= mapW || ny >= mapH) continue;
            int r = ranks[ny * mapW + nx];
            if (r <= own || r > edgeRanks || edges[r - 1][at] < 0) continue;
            int i = count++;
            while (i > 0 && rank[i - 1] > r) { rank[i] = rank[i - 1]; side[i] = side[i - 1]; i--; }
            rank[i] = r;
            side[i] = at;
        }
    for (int i = 0; i < count; i++)
        C2D_DrawImageAt(atlasImage(sheet, edges[rank[i] - 1][side[i]]), x * TILE - camX, y * TILE - camY,
                        0.5f, NULL, 1.0f, 1.0f);
}

static void drawScreen(int cell, float x, float y, float side, float depth);      // logic_ui.inc
static void drawMap(C2D_SpriteSheet sheet, int camX, int camY) {
    int x0 = camX / TILE - MARGIN, x1 = (camX + viewW) / TILE + MARGIN;
    int y0 = camY / TILE - MARGIN, y1 = (camY + SCREEN_H) / TILE + MARGIN;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= mapW) x1 = mapW - 1;
    if (y1 >= mapH) y1 = mapH - 1;

    for (int l = 0; l < 3; l++) {
        if (l == 1)                                           // the floor's borders, under ores and walls
            for (int y = camY / TILE; y <= (camY + SCREEN_H - 1) / TILE && y < mapH; y++)
                for (int x = camX / TILE; x <= (camX + viewW - 1) / TILE && x < mapW; x++) drawEdges(sheet, x, y, camX, camY);
        for (int y = y0; y <= y1; y++) {
            for (int x = x0; x <= x1; x++) {
                int id = layers[l][y * mapW + x];
                if (id < 0) continue;
                C2D_Image img = atlasImage(sheet, id);
                int w = img.subtex->width, h = img.subtex->height;
                int cx = x * TILE + TILE / 2, cy = y * TILE + TILE / 2;
                if (w >= 2 * TILE && (w / TILE) % 2 == 0) { cx += TILE / 2; cy -= TILE / 2; }
                int left = cx - w / 2 - camX, top = cy - h / 2 - camY;
                if (left >= viewW || top >= SCREEN_H || left + w <= 0 || top + h <= 0) continue;
                C2D_DrawImageAt(img, left, top, 0.5f, NULL, 1.0f, 1.0f);
            }
        }
    }
}

// The veil over what has not been seen, and the dimmer one over what is not watched.
static void drawFog(int camX, int camY) {
    const int side = FOG_CELL * TILE;
    for (int y = camY / side; y <= (camY + SCREEN_H - 1) / side; y++)
        for (int x = camX / side; x <= (camX + viewW - 1) / side; x++) {
            bool seen = gameSeen(&game, x * FOG_CELL, y * FOG_CELL);
            if (seen && gameSighted(&game, x * FOG_CELL, y * FOG_CELL)) continue;
            C2D_DrawRectSolid(x * side - camX, y * side - camY, 0.8f, side, side, C2D_Color32(0, 0, 0, seen ? 110 : 255));
        }
}

// Rain, snow, blown sand or spores, and mist: particles over a tint, fixed to the ground they cross.
static void drawWeather(int camX, int camY, unsigned frame) {
    int now = gameWeather(&game);
    for (int kind = 1; kind < WEATHER_KINDS; kind++) {
        if (!(now >> kind & 1)) continue;
        u32 veil = kind == WEATHER_RAIN ? C2D_Color32(20, 40, 90, 40) : kind == WEATHER_SNOW ? C2D_Color32(200, 210, 230, 22)
                 : kind == WEATHER_SAND ? C2D_Color32(247, 203, 164, 55) : kind == WEATHER_SPORES ? C2D_Color32(116, 87, 206, 45)
                 : C2D_Color32(102, 102, 102, 90);
        C2D_DrawRectSolid(0, 0, 0.82f, viewW, SCREEN_H, veil);
        if (kind == WEATHER_MIST) continue;
        int count = kind == WEATHER_RAIN ? 70 : kind == WEATHER_SAND ? 30 : 55;
        float fall = kind == WEATHER_RAIN ? 7 : kind == WEATHER_SNOW ? 0.9f : 1.2f;
        float drift = kind == WEATHER_RAIN ? -1.5f : kind == WEATHER_SNOW ? 0.4f : 5.4f;
        for (int i = 0; i < count; i++) {
            unsigned seed = i * 2654435761u;
            float x = fmodf((seed % 977) + frame * drift * (1 + i % 3 * 0.15f) - camX + 97000.0f, viewW + 20) - 10;
            float y = fmodf((seed / 977 % 691) + frame * fall * (1 + i % 4 * 0.1f) - camY + 69100.0f, SCREEN_H + 20) - 10;
            if (kind == WEATHER_RAIN) C2D_DrawLine(x, y, C2D_Color32(150, 180, 255, 150), x - 2, y + 8, C2D_Color32(150, 180, 255, 150), 1, 0.83f);
            else if (kind == WEATHER_SAND) C2D_DrawCircleSolid(x, y, 0.83f, 5 + i % 7, C2D_Color32(247, 203, 164, 40));
            else C2D_DrawCircleSolid(x, y, 0.83f, 1 + i % 2, kind == WEATHER_SNOW ? C2D_Color32(255, 255, 255, 200)
                                                                                  : C2D_Color32(150, 120, 240, 190));
        }
    }
}

static void text(float x, float y, float size, u32 color, const char *str) {
    C2D_Text t;
    C2D_TextFontParse(&t, font, textBuf, str);
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.9f, size, size, color);
}

static void sprite(C2D_SpriteSheet sheet, int id, float cx, float cy, float angle, float depth, const C2D_ImageTint *tint) {
    C2D_Image img = atlasImage(sheet, id);
    float reach = (img.subtex->width > img.subtex->height ? img.subtex->width : img.subtex->height) * 0.71f;
    if (cx + reach < 0 || cx - reach > viewW || cy + reach < 0 || cy - reach > SCREEN_H) return;
    if (angle == 0)
        C2D_DrawImageAt(img, cx - img.subtex->width / 2.0f, cy - img.subtex->height / 2.0f, depth, tint, 1, 1);
    else
        C2D_DrawImageAtRotated(img, cx, cy, depth, angle, tint, 1, 1);
}

static bool onScreen(int x, int y, int camX, int camY) {
    int px = x * TILE - camX, py = y * TILE - camY;
    return px > -7 * TILE && px < viewW + TILE && py > -2 * TILE && py < SCREEN_H + 7 * TILE;   // up to 6 tiles wide
}

static void drawBuildings(C2D_SpriteSheet sheet, int camX, int camY, int frame) {
    static const float DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
    for (int i = 0; i < game.conveyorCount; i++) {
        const Conveyor *c = &game.conveyors[i];
        if (!onScreen(c->x, c->y, camX, camY)) continue;
        bool flip;
        int shape = gameConveyorShape(&game, c, &flip);
        if (flip) shape += 4;                           // mirrored 1 and 2 follow shape 4
        int belt = game.kind[c->y * game.w + c->x];
        const int *frames = belt == CELL_TICONVEYOR ? SPR_TICONVEYOR : belt == CELL_ARMORED ? SPR_ARMORBELT : belt == CELL_STACK ? SPR_STACKBELT : belt == CELL_DUCT || belt == CELL_ADUCT || belt == CELL_SURGEBELT ? SPR_DUCTBELT : SPR_CONVEYOR;
        sprite(sheet, frames[shape * 4 + (frame / 4) % 4], c->x * TILE + 8 - camX,
               c->y * TILE + 8 - camY, c->dir * (float)M_PI / 2, 0.5f, NULL);
    }
    for (int i = 0; i < game.conveyorCount; i++) {       // items above every belt
        const Conveyor *c = &game.conveyors[i];
        if (!onScreen(c->x, c->y, camX, camY)) continue;
        for (int k = 0; k < c->count; k++) {
            float off = (c->pos[k] - 0.5f) * TILE;
            sprite(sheet, SPR_ITEM[c->item[k] - 1], c->x * TILE + 8 - camX + DX[c->dir] * off,
                   c->y * TILE + 8 - camY + DY[c->dir] * off, 0, 0.6f, NULL);
        }
    }
    for (int i = 0; i < game.drillCount; i++) {
        const Drill *d = &game.drills[i];
        const int *art = d->tool == TOOL_LDRILL ? SPR_LDRILL : d->tool == TOOL_PDRILL ? SPR_PDRILL : SPR_DRILL;
        int size = gameSize(d->tool);
        if (!onScreen(d->x, d->y, camX, camY)) continue;
        float cx = d->x * TILE + size * 8 - camX, cy = d->y * TILE + 16 - size * 8 - camY;
        bool working = d->stored < 10;
        sprite(sheet, art[0], cx, cy, 0, 0.55f, NULL);
        sprite(sheet, art[1], cx, cy, working ? (frame % 120) * (float)M_PI / 60 : 0, 0.65f, NULL);
        sprite(sheet, art[2], cx, cy, 0, 0.7f, NULL);
        sprite(sheet, SPR_ITEM[d->item - 1], cx, cy, 0, 0.75f, NULL);
        if (gameDrillPower(&game, i) <= 0 && !game.todo[d->y * game.w + d->x])        // no power reaches it
            C2D_DrawCircleSolid(cx + size * 8 - 5, cy - size * 8 + 5, 0.76f, 3, C2D_Color32(255, 210, 60, 255));
    }
}

static void blockIcon(C2D_SpriteSheet sheet, int tool, float cx, float cy);
static void blockThumb(C2D_SpriteSheet sheet, int tool, float cx, float cy, float box);

static u32 liquidTint(int fluid, int alpha) {
    return fluid == FLUID_OIL ? C2D_Color32(50, 50, 55, alpha) : fluid == FLUID_SLAG ? C2D_Color32(240, 140, 60, alpha)
         : fluid == FLUID_CRYO ? C2D_Color32(110, 230, 235, alpha) : C2D_Color32(80, 140, 230, alpha);
}

static void drawMissiles(int camX, int camY) {
    u32 body = C2D_Color32(230, 230, 240, 255), fire = C2D_Color32(255, 170, 70, 200);
    for (int i = 0; i < MAX_MISSILES; i++) {
        const Missile *m = &game.missiles[i];
        if (!m->life) continue;
        float x = m->x * TILE - camX, y = m->y * TILE - camY, dx = cosf(m->angle), dy = sinf(m->angle);
        float s = m->kind == 3 ? 5 : 9;
        C2D_DrawLine(x - dx * s, y - dy * s, fire, x - dx * s * 2.4f, y - dy * s * 2.4f, fire, 2, 0.85f);
        C2D_DrawTriangle(x + dx * s, y + dy * s, body, x - dx * s - dy * s / 2, y - dy * s + dx * s / 2, body,
                         x - dx * s + dy * s / 2, y - dy * s - dx * s / 2, body, 0.86f);
    }
}

// A unit's shield (bubble, arc or glow) and the effect on it.
static void drawAura(const Unit *u, float cx, float cy) {
    if (u->shield > 0 && (u->type == UNIT_QUASAR || u->type == UNIT_OCT))
        C2D_DrawCircleSolid(cx, cy, 0.785f, (u->type == UNIT_OCT ? 17.5f : 7.5f) * TILE, C2D_Color32(255, 211, 127, 38));
    else if (u->shield > 0) C2D_DrawCircleSolid(cx, cy, 0.785f, 9, C2D_Color32(255, 211, 127, 70));
    if (u->type == UNIT_TECTA && u->arc > 0)
        for (int k = -6; k <= 6; k++) {
            float turn = u->angle + k * 0.119f;
            C2D_DrawCircleSolid(cx + cosf(turn) * 5.625f * TILE, cy + sinf(turn) * 5.625f * TILE, 0.786f, 3, C2D_Color32(255, 160, 130, 170));
        }
    u32 tint = u->burn ? C2D_Color32(255, 150, 60, 200) : u->melt ? C2D_Color32(255, 90, 60, 200) : u->sap ? C2D_Color32(190, 110, 230, 200)
             : u->zap ? C2D_Color32(150, 255, 180, 200) : u->hype ? C2D_Color32(255, 230, 120, 200) : 0;
    if (tint) C2D_DrawCircleSolid(cx + 6, cy - 6, 0.787f, 2.5f, tint);
}

static void drawCombat(C2D_SpriteSheet sheet, int camX, int camY) {
    for (int i = 0; i < MAX_PUDDLES; i++) {
        if (!game.puddles[i].ticks) continue;
        int x = game.puddles[i].cell % game.w, y = game.puddles[i].cell / game.w;
        C2D_DrawCircleSolid(x * TILE + 8 - camX, y * TILE + 8 - camY, 0.505f, 8, liquidTint(game.puddles[i].fluid, 110));
    }
    for (int i = 0; i < spawnCount; i++)
        C2D_DrawCircleSolid(spawns[i][0] * TILE + 8 - camX, spawns[i][1] * TILE + 8 - camY, 0.51f, 10,
                            C2D_Color32(230, 70, 70, 120));
    for (int i = 0; i < game.defenseCount; i++) {         // power lines, under the blocks
        const Defense *a = &game.defenses[i];
        int node = game.kind[a->y * game.w + a->x];
        if ((node != CELL_NODE && node != CELL_BIGNODE) || !onScreen(a->x, a->y, camX, camY)) continue;
        u32 wire = C2D_Color32(255, 210, 90, 120);
        for (int k = 0; k < game.defenseCount; k++) {
            const Defense *b = &game.defenses[k];
            if (k != i && powerLinked(&game, a, b))
                C2D_DrawLine(a->x * TILE + 8 - camX, a->y * TILE + 8 - camY, wire,
                             b->x * TILE + 8 - camX, b->y * TILE + 8 - camY, wire, 1, 0.52f);
        }
    }
    for (int i = 0; i < game.defenseCount; i++) {
        const Defense *d = &game.defenses[i];
        if (!onScreen(d->x, d->y, camX, camY)) continue;
        int cell = d->y * game.w + d->x, kind = game.kind[cell], size = gameSize(kind - 1);
        float cx = d->x * TILE + size * 8 - camX, cy = d->y * TILE + 16 - size * 8 - camY;
        if (isTurret(kind)) {
            const int *art = kind == CELL_DUO ? SPR_DUO : kind == CELL_SCATTER ? SPR_SCATTER
                           : kind == CELL_HAIL ? SPR_HAIL : kind == CELL_SALVO ? SPR_SALVO : kind == CELL_ARC ? SPR_ARC
                           : kind == CELL_LANCER ? SPR_LANCER : kind == CELL_RIPPLE ? SPR_RIPPLE
                           : kind == CELL_FUSE ? SPR_FUSE : kind == CELL_WAVE ? SPR_WAVE : kind == CELL_TSUNAMI ? SPR_TSUNAMI : kind == CELL_PARALLAX ? SPR_PARALLAX : kind == CELL_SEGMENT ? SPR_SEGMENT : kind == CELL_SWARMER ? SPR_SWARMER : kind == CELL_CYCLONE ? SPR_CYCLONE : kind == CELL_SPECTRE ? SPR_SPECTRE : kind == CELL_MELTDOWN ? SPR_MELTDOWN : kind == CELL_FORESHADOW ? SPR_FORESHADOW
                           : kind == CELL_BREACH ? SPR_BREACH : kind == CELL_DIFFUSE ? SPR_DIFFUSE : kind == CELL_SUBLIMATE ? SPR_SUBLIMATE
                           : kind == CELL_TITAN ? SPR_TITAN : kind == CELL_DISPERSE ? SPR_DISPERSE : kind == CELL_AFFLICT ? SPR_AFFLICT
                           : kind == CELL_LUSTRE ? SPR_LUSTRE : kind == CELL_SCATHE ? SPR_SCATHE : kind == CELL_SMITE ? SPR_SMITE
                           : kind == CELL_MALIGN ? SPR_MALIGN
                           : SPR_SCORCH;
            if (kind == CELL_FUSE && d->progress > 0)
                for (int k = -1; k <= 1; k++)
                    C2D_DrawLine(cx, cy, C2D_Color32(255, 220, 140, 220),
                                 cx + cosf(d->angle + k * 0.3f) * FUSE_RANGE * TILE,
                                 cy + sinf(d->angle + k * 0.3f) * FUSE_RANGE * TILE, C2D_Color32(255, 220, 140, 40), 4, 0.77f);
            if (kind == CELL_SCORCH && d->progress > 0) {
                u32 flame = C2D_Color32(255, 140, 50, 170), none = C2D_Color32(255, 200, 80, 40);
                float reach = SCORCH_RANGE * TILE;
                C2D_DrawTriangle(cx, cy, flame,
                                 cx + cosf(d->angle - 0.12f) * reach, cy + sinf(d->angle - 0.12f) * reach, none,
                                 cx + cosf(d->angle + 0.12f) * reach, cy + sinf(d->angle + 0.12f) * reach, none, 0.77f);
            }
            sprite(sheet, art[0], cx, cy, 0, 0.55f, NULL);
            sprite(sheet, art[1], cx, cy, d->angle + (float)M_PI / 2, 0.65f, NULL);
            int wanted = kind == CELL_DUO || kind == CELL_SALVO ? ITEM_COPPER : kind == CELL_SCATTER ? ITEM_LEAD
                       : kind == CELL_HAIL ? ITEM_GRAPHITE : ITEM_COAL;
            if (kind == CELL_MELTDOWN && d->ammo > 0) {
                float reach = MELTDOWN_RANGE * TILE, bx = cx + cosf(d->angle) * reach, by = cy + sinf(d->angle) * reach;
                C2D_DrawLine(cx, cy, C2D_Color32(236, 116, 88, 200), bx, by, C2D_Color32(236, 116, 88, 120), 9, 0.77f);
                C2D_DrawLine(cx, cy, C2D_Color32(255, 255, 255, 230), bx, by, C2D_Color32(255, 255, 255, 150), 3, 0.78f);
            }
            if (kind == CELL_PARALLAX && d->progress > 0)
                C2D_DrawLine(cx, cy, C2D_Color32(160, 190, 255, 200), cx + cosf(d->angle) * d->progress * TILE,
                             cy + sinf(d->angle) * d->progress * TILE, C2D_Color32(160, 190, 255, 120), 3, 0.77f);
            if (kind >= CELL_SUBLIMATE && kind <= CELL_MALIGN) {
                if (d->held[0]) {                                  // a beam
                    float reach = (kind == CELL_SUBLIMATE ? 16.25f : 31.25f) * TILE;
                    C2D_DrawLine(cx, cy, C2D_Color32(225, 137, 245, 210), cx + cosf(d->angle) * reach, cy + sinf(d->angle) * reach,
                                 C2D_Color32(145, 164, 255, 120), 6, 0.77f);
                }
            } else if (kind == CELL_BREACH || kind == CELL_DIFFUSE) {
                if (!d->ammo) sprite(sheet, SPR_ITEM[(kind == CELL_BREACH ? ITEM_BERYLLIUM : ITEM_GRAPHITE) - 1], cx + size * 5, cy - size * 5, 0, 0.7f, NULL);
            } else if (kind == CELL_WAVE || kind == CELL_TSUNAMI) {      // dry
                if (game.liquid[cell] < 1) C2D_DrawCircleSolid(cx + size * 5, cy - size * 5, 0.7f, 3, C2D_Color32(80, 130, 240, 255));
            } else if (kind == CELL_ARC || kind == CELL_LANCER || kind == CELL_PARALLAX || kind == CELL_SEGMENT || kind == CELL_MELTDOWN) {
                if (d->item <= 0) C2D_DrawCircleSolid(cx + size * 5, cy - size * 5, 0.7f, 2, C2D_Color32(240, 70, 70, 255));
            } else {
                if (kind == CELL_RIPPLE) wanted = ITEM_GRAPHITE;
                if (kind == CELL_FUSE) wanted = ITEM_TITANIUM;
                if (kind == CELL_SWARMER || kind == CELL_FORESHADOW) wanted = ITEM_SURGE;
                if (kind == CELL_CYCLONE) wanted = ITEM_METAGLASS;
                if (kind == CELL_SPECTRE) wanted = ITEM_GRAPHITE;
                if (!d->ammo) sprite(sheet, SPR_ITEM[wanted - 1], cx + size * 5, cy - size * 5, 0, 0.7f, NULL);
            }
        } else if (kind == CELL_CONDUIT || kind == CELL_PCONDUIT || kind == CELL_PLCONDUIT || kind == CELL_RCONDUIT) {
            bool flip;
            int shape = gameConduitShape(&game, d, &flip);
            if (flip) shape += 4;                           // mirrored 1 and 2 follow shape 4
            float turn = d->from * (float)M_PI / 2;
            sprite(sheet, SPR_PIPE_BOTTOM[shape], cx, cy, turn, 0.55f, NULL);
            float full = game.liquid[cell] / (kind == CELL_CONDUIT ? CONDUIT_LIQUID : kind == CELL_PCONDUIT ? PCONDUIT_LIQUID : kind == CELL_RCONDUIT ? RCONDUIT_LIQUID : PLCONDUIT_LIQUID);
            if (full > 0.01f) {
                C2D_ImageTint liquid;
                C2D_PlainImageTint(&liquid, liquidColor(game.fluid[cell], (u8)(90 + 165 * (full > 1 ? 1 : full))), 1.0f);
                sprite(sheet, SPR_PIPE_BOTTOM[shape], cx, cy, turn, 0.56f, &liquid);
            }
            const int *top = kind == CELL_CONDUIT ? SPR_PIPE : kind == CELL_PCONDUIT ? SPR_PPIPE : kind == CELL_RCONDUIT ? SPR_RPIPE : SPR_PLPIPE;
            sprite(sheet, top[shape], cx, cy, turn, 0.6f, NULL);
        } else if (kind == CELL_DOOR || kind == CELL_BIGDOOR || (kind == CELL_BLASTDOOR && d->item)) {
            const int *art = kind == CELL_DOOR ? SPR_DOOR : SPR_BIGDOOR;
            sprite(sheet, art[d->item ? 1 : 0], cx, cy, 0, 0.55f, NULL);
        } else if (kind == CELL_SWITCH) {
            sprite(sheet, d->item ? SPR_SWITCHON[0] : SPR_SWITCH[0], cx, cy, 0, 0.55f, NULL);
        } else if (kind == CELL_DISPLAY || kind == CELL_BIGDISPLAY) {
            blockIcon(sheet, kind - 1, cx, cy);
            float side = size * TILE - 2 * size;
            drawScreen(cell, cx - side / 2, cy - side / 2, side, 0.6f);
        } else if (kind == CELL_REPAIR || kind == CELL_REPAIRTURRET) {
            const int *art = kind == CELL_REPAIR ? SPR_REPAIR : SPR_REPAIRTURRET;
            sprite(sheet, art[0], cx, cy, 0, 0.55f, NULL);
            sprite(sheet, art[1], cx, cy, d->angle + (float)M_PI / 2, 0.6f, NULL);
        } else {
            blockIcon(sheet, kind - 1, cx, cy);
            if ((kind >= CELL_PAYCONVEYOR && kind <= CELL_DECONSTRUCTOR) || gameDirected(kind - 1)) {
                C2D_DrawRectSolid(cx + ((d->from == 0) - (d->from == 2)) * size * 6 - 2, cy + ((d->from == 1) - (d->from == 3)) * size * 6 - 2,
                                  0.82f, 4, 4, C2D_Color32(255, 211, 127, 255));
                if (d->held[0]) blockIcon(sheet, d->held[0] - 1, cx, cy);
            }
            float room = kind == CELL_LCONTAINER ? LCONTAINER_LIQUID : kind == CELL_LTANK ? LTANK_LIQUID
                       : kind == CELL_ERLCONTAINER ? ERLCONTAINER_LIQUID : kind == CELL_ERLTANK ? ERLTANK_LIQUID
                       : kind == CELL_LROUTER || kind == CELL_ERLROUTER ? LROUTER_LIQUID : 0;
            if (room && game.liquid[cell] > 1) {                  // what it holds, in the middle
                float full = game.liquid[cell] / room;
                C2D_DrawCircleSolid(cx, cy, 0.8f, size > 1 ? size * 4 : 3, liquidColor(game.fluid[cell], (u8)(90 + 165 * (full > 1 ? 1 : full))));
            }
            if (kind == CELL_REACTOR && d->angle > 0.05f)          // heat
                C2D_DrawRectSolid(cx - 20, cy + size * 8 - 6, 0.8f, 40 * d->angle, 3, C2D_Color32(240, 90, 70, 255));
            if (kind == CELL_FORCE && !d->next && d->item > 0 && !game.todo[cell]) {      // its shield
                C2D_DrawCircleSolid(cx, cy, 0.8f, FORCE_RADIUS * TILE, C2D_Color32(255, 211, 127, 30));
            }
            if ((isCrafter(kind) && d->angle <= 0) || ((kind >= CELL_MENDPRO && kind <= CELL_REPAIRTURRET) && d->item <= 0))
                C2D_DrawCircleSolid(cx + size * 5, cy - size * 5, 0.7f, 2, C2D_Color32(240, 70, 70, 255));
            if (kind == CELL_PRESS && d->ammo < PRESS_COAL)
                sprite(sheet, SPR_ITEM[ITEM_COAL - 1], cx + 10, cy - 10, 0, 0.7f, NULL);
            if (kind == CELL_GENERATOR && !d->ammo && d->progress <= 0)
                sprite(sheet, SPR_ITEM[ITEM_COAL - 1], cx + 5, cy - 5, 0, 0.7f, NULL);
            if (isFactory(kind)) {                       // progress, and what is missing
                const UnitPlan *p = &PLANS[factoryPlan(&game, d)];
                C2D_DrawRectSolid(cx - 20, cy + size * 8 - 6, 0.75f, 40 * d->progress / p->ticks, 3, C2D_Color32(255, 211, 127, 255));
                for (int k = 0, x = -10; k < 4; k++)
                    if (p->amount[k] && d->held[p->item[k]] < p->amount[k]) { sprite(sheet, SPR_ITEM[p->item[k] - 1], cx + x, cy - size * 6, 0, 0.75f, NULL); x += 10; }
                if (kind >= CELL_TANKASSEMBLER && kind <= CELL_MECHASSEMBLER) {      // units and walls it holds
                    int unit, units, wall, walls;
                    gameAssembly(&game, d, &unit, &units, &wall, &walls);
                    char have[32];
                    snprintf(have, sizeof have, "%d/%d  %d/%d", d->queue[0][0], units, d->queue[0][1], walls);
                    text(cx - 26, cy - size * 8, 0.38f, C2D_Color32(255, 211, 127, 255), have);
                }
            }
            if ((kind == CELL_KILN || kind == CELL_SMELTER || isFactory(kind)) && d->angle <= 0)
                C2D_DrawCircleSolid(cx + 10, cy - 10, 0.7f, 2, C2D_Color32(240, 70, 70, 255));
            if (kind == CELL_STEAM && game.liquid[cell] < STEAM_WATER)
                C2D_DrawCircleSolid(cx + 10, cy - 10, 0.7f, 3, C2D_Color32(80, 130, 240, 255));
            if (kind == CELL_MENDER && !d->item)           // red dot: no power
                C2D_DrawCircleSolid(cx + 5, cy - 5, 0.7f, 2, C2D_Color32(240, 70, 70, 255));
        }
        if (game.damage[cell] > 0) {
            float left = 1 - game.damage[cell] / BLOCKS[kind - 1].health, half = size * 7;
            C2D_DrawRectSolid(cx - half, cy + size * 8 - 2, 0.75f, 2 * half * left, 2, C2D_Color32(240, 90, 90, 255));
        }
    }
    for (int i = 0; i < game.defenseCount; i++) {          // spans, and the item a block is set to
        const Defense *d = &game.defenses[i];
        int kind = game.kind[d->y * game.w + d->x], to;
        float x = d->x * TILE + 8 - camX, y = d->y * TILE + 8 - camY;
        if ((kind == CELL_BRIDGE || kind == CELL_BCONDUIT || kind == CELL_ERBCONDUIT || kind == CELL_PHBRIDGE || kind == CELL_PHCONDUIT) && (to = gameBridgeEnd(&game, d)) >= 0) {
            u32 span = kind == CELL_BRIDGE || kind == CELL_PHBRIDGE ? C2D_Color32(230, 190, 130, 150) : C2D_Color32(120, 150, 240, 150);
            C2D_DrawLine(x, y, span, to % game.w * TILE + 8 - camX, to / game.w * TILE + 8 - camY, span, 5, 0.66f);
        }
        if (gameConfigurable(&game, d->x, d->y) && d->ammo && onScreen(d->x, d->y, camX, camY))
            sprite(sheet, SPR_ITEM[d->ammo - 1], x, y, 0, 0.67f, NULL);
    }
    if (game.coreLevel)
        sprite(sheet, SECTORS[game.sector].planet ? (game.coreLevel == 1 ? SPR_CITADEL[0] : SPR_ACROPOLIS[0])
               : game.coreLevel == 1 ? SPR_FOUNDATION[0] : SPR_NUCLEUS[0],
               game.coreLeft * TILE + game.coreSize * 8 - camX, game.coreTop * TILE + game.coreSize * 8 - camY, 0, 0.6f, NULL);
    for (int i = 0; i < game.defenseCount; i++) {
        const Defense *d = &game.defenses[i];
        if (game.kind[d->y * game.w + d->x] != CELL_MASSDRIVER || d->item <= 0 || !d->ammo) continue;
        int to = d->ammo - 1;
        C2D_DrawLine(d->x * TILE + 24 - camX, d->y * TILE - 8 - camY, C2D_Color32(255, 211, 127, 200),
                     to % game.w * TILE + 24 - camX, to / game.w * TILE - 8 - camY, C2D_Color32(255, 211, 127, 200), 3, 0.7f);
    }
    // the enemy base, tinted red
    C2D_ImageTint red;
    C2D_PlainImageTint(&red, C2D_Color32(230, 70, 70, 255), 0.25f);
    // only what is on screen is looked at: an enemy base may hold tens of thousands of buildings
    static int shown[4096];
    int shownCount = 0;
    for (int ty = (int)(camY / TILE) - 6; ty <= (int)((camY + SCREEN_H) / TILE) + 6; ty++)
        for (int tx = (int)(camX / TILE) - 6; tx <= (int)((camX + viewW) / TILE) + 6; tx++) {
            if (tx < 0 || ty < 0 || tx >= game.w || ty >= game.h || !game.foeAt[ty * game.w + tx]) continue;
            const Foe *o = &game.foes[game.foeAt[ty * game.w + tx] - 1];
            if (tx == o->x && ty == o->y && shownCount < 4096) shown[shownCount++] = game.foeAt[ty * game.w + tx] - 1;
        }
    for (int n = 0; n < shownCount; n++) {
        const Foe *o = &game.foes[shown[n]];
        float cx = o->x * TILE + o->size * 8 - camX, cy = o->y * TILE + 16 - o->size * 8 - camY;
        if (cx < -48 || cy < -48 || cx > viewW + 48 || cy > SCREEN_H + 48) continue;
        if (o->type >= FOE_TURRET) {
            sprite(sheet, SPR_BASE[o->size > 4 ? 3 : o->size - 1], cx, cy, 0, 0.55f, &red);
            sprite(sheet, o->sprite, cx, cy, o->angle + (float)M_PI / 2, 0.65f, &red);
        } else sprite(sheet, o->sprite, cx, cy, 0, 0.55f, &red);
        int lacks = o->type ? gameFoeStarved(&game, shown[n]) : 0;
        if (lacks && o->type >= FOE_TURRET)                      // no current (yellow) or no ammunition (red)
            C2D_DrawCircleSolid(cx + o->size * 5, cy - o->size * 5, 0.74f, 3,
                                lacks == 1 ? C2D_Color32(255, 211, 80, 255) : C2D_Color32(240, 70, 70, 255));
        if (o->hp < o->max) {
            float half = o->size * 7;
            C2D_DrawRectSolid(cx - half, cy + o->size * 8 - 2, 0.75f, 2 * half * o->hp / o->max, 2,
                              C2D_Color32(240, 90, 90, 255));
        }
    }
    for (int i = 0; i < game.foeCount; i++) {           // the edge of the enemy shields
        const Foe *o = &game.foes[i];
        if (!gameShieldUp(o)) continue;
        float cx = o->x * TILE + o->size * 8 - camX, cy = o->y * TILE + 16 - o->size * 8 - camY, r = 12.7125f * TILE;
        if (cx < -r || cy < -r || cx > viewW + r || cy > SCREEN_H + r) continue;
        u32 edge = C2D_Color32(255, 120, 100, 200), fill = C2D_Color32(230, 70, 70, 30);
        for (int k = 0; k < 6; k++) {
            float a = k * (float)M_PI / 3, b = a + (float)M_PI / 3;
            float ax = cx + cosf(a) * r, ay = cy + sinf(a) * r, bx = cx + cosf(b) * r, by = cy + sinf(b) * r;
            C2D_DrawTriangle(cx, cy, fill, ax, ay, fill, bx, by, fill, 0.8f);
            C2D_DrawLine(ax, ay, edge, bx, by, edge, 2, 0.81f);
        }
    }
    for (int i = 0; i < game.allyCount; i++)            // where the selected ones are going
        if (game.chosen[i] && game.order[i])
            C2D_DrawCircleSolid(game.orderX[i] * TILE - camX, game.orderY[i] * TILE - camY, 0.55f, 6,
                                game.order[i] == ORDER_ATTACK ? C2D_Color32(240, 90, 90, 160) : C2D_Color32(120, 220, 120, 160));
    for (int i = 0; i < game.allyCount; i++) {          // your own units, ringed in yellow
        const Unit *u = &game.allies[i];
        float cx = u->x * TILE - camX, cy = u->y * TILE - camY, a = u->angle + (float)M_PI / 2;
        if (cx < -24 || cy < -24 || cx > viewW + 24 || cy > SCREEN_H + 24) continue;
        C2D_DrawCircleSolid(cx, cy, 0.56f, game.chosen[i] ? 10 : 7,
                            game.chosen[i] ? C2D_Color32(120, 220, 120, 210) : C2D_Color32(255, 211, 127, 110));
        if (!u->aloft) sprite(sheet, SPR_LEGS[u->type], cx, cy, a, 0.76f, NULL);
        else C2D_DrawCircleSolid(cx + 3, cy + 6, 0.57f, 5, C2D_Color32(0, 0, 0, 90));      // its shadow
        sprite(sheet, SPR_UNIT[u->type], cx, u->aloft ? cy - 4 : cy, a, 0.78f, NULL);
        drawAura(u, cx, cy);
        for (int k = gameCarried(&game, i); k-- > 0;) C2D_DrawCircleSolid(cx - 6 + 4 * k, cy + 9, 0.79f, 2, C2D_Color32(255, 211, 127, 255));
    }
    for (int i = 0; i < game.unitCount; i++) {
        const Unit *u = &game.units[i];
        float cx = u->x * TILE - camX, cy = u->y * TILE - camY, a = u->angle + (float)M_PI / 2;
        if (cx < -24 || cy < -24 || cx > viewW + 24 || cy > SCREEN_H + 24 || !gameSighted(&game, (int)u->x, (int)u->y)) continue;
        if (u->effect == STATUS_BOSS) C2D_DrawCircleSolid(cx, cy, 0.755f, 11, C2D_Color32(242, 85, 85, 120));
        if (game.soak[i]) C2D_DrawCircleSolid(cx, cy, 0.757f, 8, liquidTint(game.soak[i] >> 8, 130));
        if (!unitFlies(u->type)) sprite(sheet, SPR_LEGS[u->type], cx, cy, a, 0.76f, NULL);
        sprite(sheet, SPR_UNIT[u->type], cx, cy, a, 0.78f, NULL);
        drawAura(u, cx, cy);
    }
    const Drone *p = &game.drone;
    if (!p->respawn) {
        float cx = p->x * TILE - camX, cy = p->y * TILE - camY;
        if (p->mineCell >= 0) {                          // mining beam
            u32 c = C2D_Color32(255, 211, 127, 200);
            C2D_DrawLine(cx, cy, c, (p->mineCell % game.w) * TILE + 8 - camX,
                         (p->mineCell / game.w) * TILE + 8 - camY, c, 2, 0.8f);
        }
        sprite(sheet, SPR_ALPHA[0], cx, cy, p->angle + (float)M_PI / 2, 0.82f, NULL);
    }
    for (int i = 0; i < game.bulletCount; i++) {
        const Bullet *b = &game.bullets[i];
        u32 c = b->flame ? C2D_Color32(255, 140, 50, 255)
              : b->enemy ? C2D_Color32(255, 90, 90, 255) : C2D_Color32(217, 157, 115, 255);
        C2D_DrawCircleSolid(b->x * TILE - camX, b->y * TILE - camY, 0.79f, b->flame ? 4 : 2, c);
    }
}

// Blocks still to be built are shaded; the drone works on the one with a beam.
static void drawPending(int camX, int camY) {
    for (int i = 0; i < game.pendingCount; i++) {
        int cell = game.pending[i];
        if (!game.todo[cell]) continue;
        int tool = game.kind[cell] - 1, size = gameSize(tool);
        int x = cell % game.w, y = cell / game.w;
        if (!onScreen(x, y, camX, camY)) continue;
        float px = x * TILE - camX, py = (y - size + 1) * TILE - camY, side = size * TILE;
        C2D_DrawRectSolid(px, py, 0.8f, side, side, C2D_Color32(0, 0, 0, 160));
        float done = 1 - game.todo[cell] / (float)BLOCKS[tool].buildTicks;
        C2D_DrawRectSolid(px, py + side - 2, 0.8f, side * done, 2, C2D_Color32(255, 211, 127, 255));
        if (cell == game.building && !game.drone.respawn) {
            u32 c = C2D_Color32(255, 211, 127, 180);
            C2D_DrawLine(game.drone.x * TILE - camX, game.drone.y * TILE - camY, c,
                         px + side / 2, py + side / 2, c, 2, 0.8f);
        }
    }
}

// Pause and end of sector, always on the top screen.
static void drawState(bool paused) {
    if (!paused && game.state == STATE_PLAYING) return;
    C2D_DrawRectSolid(80, 92, 0.89f, 240, 56, C2D_Color32(0, 0, 0, 220));
    text(100, 100, 0.75f, C2D_Color32(255, 211, 127, 255), game.state == STATE_WON ? (game.invaded ? L("Sector defended!", "Secteur défendu !") : L("Sector captured!", "Secteur capturé !"))
         : game.state == STATE_LOST ? (game.invaded ? L("Sector lost", "Secteur perdu") : L("Core destroyed", "Noyau détruit")) : L("Paused", "En pause"));
    text(100, 128, 0.45f, 0xffffffff, game.state == STATE_PLAYING ? L("Tap the icon to resume", "Touche l'icône pour reprendre")
         : L("START: main menu", "START : menu principal"));
}

// The sector's own objective, where the tutorial would be.
static void drawGoal(bool building) {
    char said[256];
    int have, need, lines = 1;
    if (!gameObjective(&game, settings.french, said, sizeof said, &have, &need)) return;
    for (const char *c = said; *c; c++) lines += *c == '\n';
    float x = building ? 70 : 4, y = building ? 160 : 4, h = 26 + lines * 13;
    C2D_DrawRectSolid(x, y, 0.85f, 312, h, C2D_Color32(0, 0, 0, 200));
    C2D_DrawRectSolid(x, y, 0.86f, 2, h, C2D_Color32(255, 211, 127, 255));
    char title[40];
    if (need) snprintf(title, sizeof title, L("Objective: %d/%d", "Objectif : %d/%d"), have > need ? need : have, need);
    else snprintf(title, sizeof title, "%s", L("Objective", "Objectif"));
    text(x + 8, y + 4, 0.42f, C2D_Color32(255, 211, 127, 255), title);
    if (!building) text(x + 220, y + 6, 0.32f, C2D_Color32(150, 150, 150, 255), L("Hold X: hide", "X long : masquer"));
    text(x + 8, y + 19, 0.4f, 0xffffffff, said);
}

// The tutorial's current step, on the top screen: over the map, or over the menu while building.
static void drawObjective(bool building) {
    const char *lesson = gameTutorialText(&game, settings.french);
    if (game.state != STATE_PLAYING) return;
    if (!lesson) { drawGoal(building); return; }
    int have, need, tool = gameTutorialTool(&game);
    gameTutorialProgress(&game, &have, &need);
    bool research = tool >= 0 && !bitHas(&game.unlocked, tool);
    float x = building ? 70 : 4, y = building ? 160 : 4, h = research ? 74 : 60;
    C2D_DrawRectSolid(x, y, 0.85f, 260, h, C2D_Color32(0, 0, 0, 240));
    C2D_DrawRectSolid(x, y, 0.86f, 2, h, C2D_Color32(255, 211, 127, 255));
    char title[40];
    if (need) snprintf(title, sizeof title, L("Objective: %d/%d", "Objectif : %d/%d"), have, need);
    else snprintf(title, sizeof title, "%s", L("Objective", "Objectif"));
    text(x + 8, y + 4, 0.45f, C2D_Color32(255, 211, 127, 255), title);
    if (!building) text(x + 170, y + 6, 0.34f, C2D_Color32(150, 150, 150, 255), L("Hold X: skip", "X long : passer"));
    text(x + 8, y + 20, 0.42f, 0xffffffff, lesson);
    if (research) text(x + 8, y + 56, 0.4f, C2D_Color32(240, 120, 120, 255), L("Research it: icon at the bottom right.", "À rechercher : icône en bas à droite."));
}

// The health of the Guardians on the field, as the game shows it.
static void drawGuardian(void) {
    float health = 0, full = 0;
    int count = 0;
    for (int i = 0; i < game.unitCount; i++) {
        const Unit *u = &game.units[i];
        if (u->effect != STATUS_BOSS) continue;
        count++;
        health += u->hp;
        full += unitHealth(u->type, u->effect) * game.healthScale;
    }
    if (!count || game.state != STATE_PLAYING) return;
    C2D_DrawRectSolid(270, 4, 0.85f, 126, 26, C2D_Color32(0, 0, 0, 235));
    char line[32];
    if (count > 1) snprintf(line, sizeof line, "%s x%d", L("Guardian", "Gardien"), count);
    else snprintf(line, sizeof line, "%s", L("Guardian", "Gardien"));
    text(276, 6, 0.42f, C2D_Color32(242, 85, 85, 255), line);
    C2D_DrawRectSolid(276, 21, 0.87f, 114 * (health < full ? health / full : 1), 5, C2D_Color32(242, 85, 85, 255));
}

// A passing message and the frame rate, on the top screen.
static void drawNotes(void) {
    if (toastTime > 0) {
        toastTime--;
        C2D_DrawRectSolid(40, 204, 0.92f, 320, 24, C2D_Color32(0, 0, 0, 235));
        C2D_DrawRectSolid(40, 204, 0.93f, 320, 2, C2D_Color32(240, 70, 70, 255));
        text(52, 209, 0.45f, C2D_Color32(255, 160, 160, 255), toast);
    }
    static int frames, rate;
    static u64 since;
    frames++;
    if (osGetTime() - since >= 1000) {
        rate = frames;
        frames = 0;
        since = osGetTime();
    }
    if (settings.fps) {
        char line[24];
        snprintf(line, sizeof line, "%d %s", rate, L("fps", "img/s"));
        C2D_DrawRectSolid(344, 226, 0.92f, 56, 14, C2D_Color32(0, 0, 0, 220));
        text(348, 227, 0.36f, C2D_Color32(130, 220, 130, 255), line);
    }
}

#include "music.inc"

static void click(int sound) { sfxPlay(sound, settings.sfx / 10.0f, 0); }

// What the game made heard: fainter and to one side the further it is from the middle of the view.
static void playHeard(Game *g, float cx, float cy) {
    for (int i = 0; i < g->heardCount; i++) {
        const Heard *h = &g->heard[i];
        float dx = h->x - cx, near = h->x < 0 ? 1 : 1 - (hypotf(dx, h->y - cy) - 10) / 30;
        sfxPlay(h->id, settings.sfx / 10.0f * (near > 1 ? 1 : near), h->x < 0 ? 0 : clampf(dx / 20, -0.7f, 0.7f));
    }
    g->heardCount = 0;
}

// What a block hums while it works, and how loud (the game's own loops and volumes).
static int hum(int kind, const Defense *d, float *volume) {
    switch (kind) {
    case CELL_KILN: case CELL_SMELTER: case CELL_CRUCIBLE: *volume = 0.07f; return LOOP_SMELTER;
    case CELL_GENERATOR: *volume = 0.03f; return d->progress > 0 ? LOOP_SMELTER : 0;
    case CELL_STEAM: *volume = 0.06f; return d->progress > 0 ? LOOP_SMELTER : 0;
    case CELL_THERMAL: case CELL_CONDENSER: *volume = 0.06f; return LOOP_HUM;
    case CELL_EHEATER: case CELL_PHASEHEATER: *volume = 0.06f; return LOOP_HUM;
    case CELL_PYRATITE: *volume = 0.1f; return LOOP_MACHINE_SPIN;
    case CELL_BLASTMIXER: *volume = 0.12f; return LOOP_MACHINE_SPIN;
    case CELL_PULVERIZER: *volume = 0.025f; return LOOP_GRIND;
    case CELL_PHASESYNTH: *volume = 0.04f; return LOOP_TECH;
    case CELL_SURGECRUCIBLE: *volume = 0.9f; return LOOP_SMELTER;
    case CELL_DIFF: *volume = 0.12f; return LOOP_DIFFERENTIAL;
    case CELL_REACTOR: *volume = 0.11f; return LOOP_THORIUM_REACTOR;
    case CELL_IMPACT: *volume = 0.08f; return LOOP_PULSE;
    case CELL_FLUXGEN: *volume = 0.15f; return LOOP_FLUX;
    case CELL_NEOGEN: *volume = 0.2f; return LOOP_BIO;
    case CELL_CULTIVATOR: *volume = 0.075f; return LOOP_CULTIVATOR;
    case CELL_CRUSHER: *volume = 0.04f; return LOOP_DRILL;
    case CELL_LCRUSHER: *volume = 0.08f; return LOOP_DRILL;
    case CELL_BORE: case CELL_LBORE: *volume = 0.03f; return LOOP_MINE_BEAM;
    case CELL_IMPACTDRILL: case CELL_ERUPTION: *volume = 0.03f; return LOOP_DRILL;
    case CELL_FORCE: *volume = 0.1f; return d->next ? 0 : LOOP_SHIELD;
    case CELL_REGEN: *volume = 0.45f; return LOOP_REGEN;
    default:
        if (isCrafter(kind)) { *volume = 0.05f; return LOOP_MACHINE; }
        if (isFactory(kind)) { *volume = 0.13f; return d->progress > 0 ? LOOP_UNIT_BUILDING : 0; }
        return 0;
    }
}

// The loops heard from the middle of the view: the loudest five of what works around, and the weather.
static void playLoops(float cx, float cy, bool on, unsigned frame) {
    static float sum[LOOP_COUNT];
    memset(sum, 0, sizeof sum);
    if (on) {
        #define NEAR(x, y) clampf(1 - (hypotf((x) - cx, (y) - cy) - 6) / 20, 0, 1)
        for (int i = 0; i < game.defenseCount; i++) {
            const Defense *d = &game.defenses[i];
            float near = NEAR(d->x, d->y), volume = 0;
            if (near <= 0 || game.todo[d->y * game.w + d->x]) continue;
            int loop = hum(game.kind[d->y * game.w + d->x], d, &volume);
            sum[loop] += volume * near;
        }
        for (int i = 0; i < game.drillCount; i++)
            if (game.drills[i].stored < DRILL_STORAGE) sum[LOOP_DRILL] += 0.019f * NEAR(game.drills[i].x, game.drills[i].y);
        for (int i = 0; i < game.conveyorCount; i++)
            if (game.conveyors[i].count) sum[LOOP_CONVEYOR] += 0.0022f * NEAR(game.conveyors[i].x, game.conveyors[i].y);
        if (!game.drone.respawn && game.drone.mineCell >= 0) sum[LOOP_MINE_BEAM] += 0.3f;
        if (game.building >= 0) sum[LOOP_BUILD] += 0.3f;
        #undef NEAR
        int sky = gameWeather(&game);
        if (sky & 1 << WEATHER_RAIN) sum[LOOP_RAIN] += 0.25f;
        if (sky & 1 << WEATHER_SAND) sum[LOOP_WIND] += 0.8f;
        if (sky & 1 << WEATHER_SPORES) sum[LOOP_WIND] += 0.7f;
        if (sky & 1 << WEATHER_SNOW) sum[LOOP_WIND_HOWL] += 0.02f + 0.5f * (0.5f + 0.5f * sinf(frame / 1100.0f));
    }
    for (int voice = 0; voice < LOOP_VOICES; voice++) {
        int best = 0;
        for (int i = 1; i < LOOP_COUNT; i++) if (sum[i] > sum[best]) best = i;
        sfxLoop(voice, best, settings.sfx / 10.0f * clampf(sum[best], 0, 1));
        sum[best] = 0;
    }
}

static void drawCursor(C2D_SpriteSheet sheet, int tool, int x, int y, int dir, int camX, int camY) {
    static const int *const GHOST[TOOL_COUNT] = {SPR_CONVEYOR, SPR_DRILL, &SPR_DUO[1], SPR_WALL, SPR_ROUTER,
        SPR_JUNCTION, SPR_BIGWALL, &SPR_SCATTER[1], &SPR_SCORCH[1], SPR_PRESS, SPR_PDRILL, SPR_NODE, SPR_GENERATOR, SPR_MENDER,
        SPR_PUMP, &SPR_CONDUIT[1], &SPR_LROUTER[1], SPR_LJUNCTION, SPR_STEAM, SPR_KILN, SPR_SMELTER,
        &SPR_HAIL[1], &SPR_SALVO[1], SPR_FACTORY,
        SPR_LDRILL, SPR_TIWALL, SPR_TIBIG, SPR_THWALL, SPR_THBIG, &SPR_ARC[1], &SPR_LANCER[1], &SPR_RIPPLE[1], &SPR_FUSE[1],
        SPR_AIR, SPR_ADDITIVE, SPR_MULTI, SPR_TICONVEYOR, SPR_BRIDGE, SPR_SORTER, SPR_INVSORTER, SPR_OVERFLOW, SPR_UNDERFLOW,
        SPR_DISTRIBUTOR, SPR_CONTAINER, SPR_VAULT, SPR_UNLOADER, SPR_BCONDUIT, SPR_BATTERY, SPR_BIGBATTERY, SPR_BIGNODE, SPR_SOLAR,
        &SPR_WAVE[1], &SPR_TSUNAMI[1], &SPR_PARALLAX[1], &SPR_SEGMENT[1], &SPR_SWARMER[1], &SPR_CYCLONE[1], &SPR_SPECTRE[1], &SPR_MELTDOWN[1], &SPR_FORESHADOW[1], SPR_MINE, SPR_DOOR, SPR_BIGDOOR, SPR_SCWALL, SPR_SCBIG, SPR_PLWALL, SPR_PLBIG, SPR_SUWALL, SPR_SUBIG, SPR_PHWALL, SPR_PHBIG, SPR_MENDPRO, SPR_OVERDRIVE, SPR_DOME, SPR_FORCE, &SPR_REPAIR[1], &SPR_REPAIRTURRET[1], SPR_EXTRACTOR, SPR_COMPRESSOR, SPR_SURGE, SPR_WEAVER,
        SPR_PYRATITE, SPR_BLASTMIXER, SPR_CULTIVATOR, SPR_SPOREPRESS, SPR_CENTRIFUGE, SPR_MULTIPRESS, SPR_CRUCIBLE, SPR_PULVERIZER, SPR_MELTER, SPR_SEPARATOR, SPR_DISASSEMBLER, SPR_CRYOMIXER, SPR_INCINERATOR, SPR_RPUMP, SPR_IPUMP, SPR_WEXTRACTOR, SPR_LCONTAINER, SPR_LTANK, SPR_PCONDUIT, SPR_PLCONDUIT, SPR_PHCONDUIT, SPR_BLASTDRILL, SPR_PHBRIDGE, SPR_ARMORED, SPR_DIFF, SPR_RTG, SPR_REACTOR, SPR_IMPACT, SPR_BIGSOLAR, SPR_SURGETOWER, SPR_SCHUGE, SPR_SCGIANT, SPR_NAVAL, SPR_EXPONENTIAL, SPR_TETRATIVE, SPR_FOUNDATION, SPR_NUCLEUS, SPR_ADVPAD, SPR_LANDPAD, SPR_ACCELERATOR, SPR_MASSDRIVER, SPR_STACK, SPR_DUCT, SPR_DROUTER, SPR_DBRIDGE, SPR_DOVERFLOW, SPR_BORE, SPR_CRUSHER, SPR_CONDENSER, SPR_BEAMNODE, SPR_BEWALL, SPR_BEBIG, SPR_BREACH, SPR_ARCFURNACE, SPR_TANKFAB, SPR_RCONDUIT, SPR_VCONDENSER, SPR_IMPACTDRILL, SPR_TUWALL, SPR_TUBIG, SPR_DIFFUSE, SPR_SHIPFAB, SPR_MECHFAB, SPR_ELECTROLYZER, SPR_TANKREFAB, SPR_MECHREFAB, SPR_SHIPREFAB, SPR_ERPUMP, SPR_OXIDATION, SPR_EHEATER, SPR_SLAGHEATER, SPR_PHASEHEATER, SPR_HEATREDIRECTOR, SPR_SMALLREDIRECTOR, SPR_HEATROUTER, SPR_CARBIDE, SPR_SURGECRUCIBLE, SPR_PHASESYNTH, SPR_CONCENTRATOR, SPR_CYANOGEN, SPR_SUBLIMATE, SPR_TITAN, SPR_DISPERSE, SPR_AFFLICT, SPR_LUSTRE, SPR_SCATHE, SPR_SMITE, SPR_MALIGN, SPR_PRIMEREFAB, SPR_TANKASSEMBLER, SPR_SHIPASSEMBLER, SPR_MECHASSEMBLER, SPR_ASMMODULE, SPR_BLASTDOOR, SPR_ERSUWALL, SPR_ERSUBIG, SPR_SHIELDWALL, SPR_CAWALL, SPR_CABIG, SPR_ERLJUNCTION, SPR_ERBCONDUIT, SPR_ERLROUTER, SPR_ERLCONTAINER, SPR_ERLTANK, SPR_ERCONTAINER, SPR_ERVAULT, SPR_DUNLOADER, SPR_SLAGINCINERATOR, SPR_ADUCT, SPR_SURGEBELT, SPR_SURGEROUTER, SPR_DUNDERFLOW, SPR_LBORE, SPR_ERUPTION, SPR_LCRUSHER, SPR_CHEMGEN, SPR_PYROGEN, SPR_FLUXGEN, SPR_NEOGEN, SPR_BEAMTOWER, SPR_BEAMLINK, SPR_UNITTOWER, SPR_REGEN, SPR_BUILDTOWER, SPR_SHOCKTOWER, SPR_CITADEL, SPR_ACROPOLIS, SPR_PAYCONVEYOR, SPR_PAYROUTER, SPR_PAYDRIVER, SPR_LPAYDRIVER, SPR_LOADPAY, SPR_UNLOADPAY, SPR_CONSTRUCTOR, SPR_LCONSTRUCTOR, SPR_SDECONSTRUCTOR, SPR_DECONSTRUCTOR, SPR_CARGOLOADER, SPR_CARGOPOINT, SPR_THERMAL, SPR_DIODE, SPR_RADAR, SPR_MESSAGE, SPR_SWITCH, SPR_MICRO, SPR_LOGIC, SPR_HYPER, SPR_MEMCELL, SPR_MEMBANK, SPR_DISPLAY, SPR_BIGDISPLAY, SPR_RMESSAGE};
    int size = gameSize(tool), ghost = *GHOST[tool];
    float px = x * TILE - camX, py = (y - size + 1) * TILE - camY, side = size * TILE;
    bool directed = isBelt(tool + 1) || tool == TOOL_CONDUIT || tool == TOOL_PCONDUIT || tool == TOOL_PLCONDUIT || tool == TOOL_RCONDUIT;
    bool turn = (directed || gameDirected(tool)) && game.kind[y * game.w + x] == tool + 1;
    bool ok = (turn || gameCanBuild(&game, tool, x, y) || gameCanReplace(&game, tool, x, y)) && gameFaces(&game, tool, x, y, dir);
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, ok ? C2D_Color32(255, 255, 255, 150) : C2D_Color32(230, 60, 60, 150), ok ? 0.0f : 0.8f);
    if (game.kind[y * game.w + x] == CELL_EMPTY)
        sprite(sheet, ghost, px + side / 2, py + side / 2,
               directed ? dir * (float)M_PI / 2 : 0, 0.8f, &tint);
    if (gameDirected(tool))                                // the side it will face
        C2D_DrawRectSolid(px + side / 2 + ((dir == 0) - (dir == 2)) * (side / 2 - 2) - 2,
                          py + side / 2 + ((dir == 1) - (dir == 3)) * (side / 2 - 2) - 2, 0.86f, 5, 5, C2D_Color32(255, 211, 127, 255));
    u32 c = ok ? C2D_Color32(255, 211, 127, 255) : C2D_Color32(230, 60, 60, 255);
    C2D_DrawRectSolid(px - 1, py - 1, 0.85f, side + 2, 1, c);
    C2D_DrawRectSolid(px - 1, py + side, 0.85f, side + 2, 1, c);
    C2D_DrawRectSolid(px - 1, py, 0.85f, 1, side, c);
    C2D_DrawRectSolid(px + side, py, 0.85f, 1, side, c);
}

// The blocks the stylus line will build, or the tiles it will clear.
static void drawLine(C2D_SpriteSheet sheet, int tool, bool erasing, int x0, int y0, int x1, int y1, int dir,
                     int camX, int camY) {
    int step = erasing ? 1 : gameSize(tool), along = gameLineDir(x0, y0, x1, y1, dir);
    int length = abs(x1 - x0) + abs(y1 - y0), sx = x1 > x0 ? 1 : x1 < x0 ? -1 : 0, sy = y1 > y0 ? 1 : y1 < y0 ? -1 : 0;
    for (int i = 0; i <= length; i += step) {
        int x = x0 + sx * i, y = y0 + sy * i;
        if (!onScreen(x, y, camX, camY)) continue;
        if (erasing) C2D_DrawRectSolid(x * TILE - camX, y * TILE - camY, 0.85f, TILE, TILE, C2D_Color32(230, 60, 60, 110));
        else drawCursor(sheet, tool, x, y, gameDirected(tool) ? dir : along, camX, camY);
    }
}

static const u32 WHITE = 0xffffffff;
#define ACCENT C2D_Color32(255, 211, 127, 255)
#define GRAY C2D_Color32(150, 150, 150, 255)
#define BORDER C2D_Color32(69, 69, 69, 255)

static void frameRect(float x, float y, float w, float h, u32 color) {
    C2D_DrawRectSolid(x, y, 0.5f, w, 2, color);
    C2D_DrawRectSolid(x, y + h - 2, 0.5f, w, 2, color);
    C2D_DrawRectSolid(x, y, 0.5f, 2, h, color);
    C2D_DrawRectSolid(x + w - 2, y, 0.5f, 2, h, color);
}

static void pane(float x, float y, float w, float h) {
    C2D_DrawRectSolid(x, y, 0.4f, w, h, C2D_Color32(14, 14, 16, 255));
    frameRect(x, y, w, h, BORDER);
}

// Blocks of each category, in the order of the game's menu.
// stored as tool + 1, 0 ends a list
#define PALETTE_COLS 8
#define PALETTE_ROWS 5
#define B(tool) ((tool) + 1)
static const int MENU[10][PALETTE_COLS * PALETTE_ROWS] = {
    [0] = {B(TOOL_DUO), B(TOOL_SCATTER), B(TOOL_SCORCH), B(TOOL_HAIL), B(TOOL_SALVO),
           B(TOOL_ARC), B(TOOL_LANCER), B(TOOL_RIPPLE), B(TOOL_FUSE),
           B(TOOL_WAVE), B(TOOL_TSUNAMI), B(TOOL_PARALLAX), B(TOOL_SEGMENT), B(TOOL_SWARMER), B(TOOL_CYCLONE), B(TOOL_SPECTRE), B(TOOL_MELTDOWN), B(TOOL_FORESHADOW), B(TOOL_BREACH), B(TOOL_DIFFUSE), B(TOOL_SUBLIMATE), B(TOOL_TITAN), B(TOOL_DISPERSE), B(TOOL_AFFLICT), B(TOOL_LUSTRE), B(TOOL_SCATHE), B(TOOL_SMITE), B(TOOL_MALIGN)}, [1] = {B(TOOL_DRILL), B(TOOL_PDRILL), B(TOOL_LDRILL), B(TOOL_EXTRACTOR),
           B(TOOL_BLASTDRILL), B(TOOL_CULTIVATOR), B(TOOL_WEXTRACTOR), B(TOOL_BORE), B(TOOL_CRUSHER), B(TOOL_IMPACTDRILL), B(TOOL_LBORE), B(TOOL_ERUPTION), B(TOOL_LCRUSHER)},
    [2] = {B(TOOL_CONVEYOR), B(TOOL_TICONVEYOR), B(TOOL_JUNCTION), B(TOOL_BRIDGE), B(TOOL_ROUTER), B(TOOL_DISTRIBUTOR),
           B(TOOL_SORTER), B(TOOL_INVSORTER), B(TOOL_OVERFLOW), B(TOOL_UNDERFLOW), B(TOOL_UNLOADER),
           B(TOOL_ARMORED), B(TOOL_PHBRIDGE), B(TOOL_INCINERATOR), B(TOOL_STACK), B(TOOL_MASSDRIVER), B(TOOL_DUCT), B(TOOL_DROUTER), B(TOOL_DBRIDGE), B(TOOL_DOVERFLOW), B(TOOL_ERCONTAINER), B(TOOL_ERVAULT), B(TOOL_DUNLOADER), B(TOOL_ADUCT), B(TOOL_SURGEBELT), B(TOOL_SURGEROUTER), B(TOOL_DUNDERFLOW), B(TOOL_PAYCONVEYOR), B(TOOL_PAYROUTER), B(TOOL_PAYDRIVER), B(TOOL_LPAYDRIVER), B(TOOL_LOADPAY), B(TOOL_UNLOADPAY), B(TOOL_CARGOLOADER), B(TOOL_CARGOPOINT)}, [5] = {B(TOOL_WALL), B(TOOL_BIGWALL), B(TOOL_TIWALL), B(TOOL_TIBIG), B(TOOL_THWALL), B(TOOL_THBIG),
           B(TOOL_DOOR), B(TOOL_BIGDOOR), B(TOOL_SCWALL), B(TOOL_SCBIG), B(TOOL_PLWALL), B(TOOL_PLBIG), B(TOOL_SUWALL), B(TOOL_SUBIG), B(TOOL_PHWALL), B(TOOL_PHBIG),
           B(TOOL_SCHUGE), B(TOOL_SCGIANT), B(TOOL_BEWALL), B(TOOL_BEBIG), B(TOOL_TUWALL), B(TOOL_TUBIG), B(TOOL_BLASTDOOR), B(TOOL_ERSUWALL), B(TOOL_ERSUBIG), B(TOOL_SHIELDWALL), B(TOOL_CAWALL), B(TOOL_CABIG)}, [6] = {B(TOOL_PRESS), B(TOOL_SMELTER), B(TOOL_KILN), B(TOOL_COMPRESSOR), B(TOOL_SURGE), B(TOOL_WEAVER),
           B(TOOL_PYRATITE), B(TOOL_BLASTMIXER), B(TOOL_MULTIPRESS), B(TOOL_CRUCIBLE), B(TOOL_CENTRIFUGE), B(TOOL_SPOREPRESS), B(TOOL_PULVERIZER), B(TOOL_MELTER), B(TOOL_SEPARATOR), B(TOOL_DISASSEMBLER), B(TOOL_CRYOMIXER), B(TOOL_ARCFURNACE), B(TOOL_VCONDENSER), B(TOOL_ELECTROLYZER), B(TOOL_OXIDATION), B(TOOL_CARBIDE), B(TOOL_SURGECRUCIBLE), B(TOOL_PHASESYNTH), B(TOOL_CONCENTRATOR), B(TOOL_CYANOGEN), B(TOOL_SLAGINCINERATOR), B(TOOL_CONSTRUCTOR), B(TOOL_LCONSTRUCTOR), B(TOOL_SDECONSTRUCTOR), B(TOOL_DECONSTRUCTOR)},
    [3] = {B(TOOL_PUMP), B(TOOL_CONDUIT), B(TOOL_LJUNCTION), B(TOOL_LROUTER), B(TOOL_BCONDUIT),
           B(TOOL_RPUMP), B(TOOL_IPUMP), B(TOOL_PCONDUIT), B(TOOL_PLCONDUIT), B(TOOL_PHCONDUIT), B(TOOL_LCONTAINER), B(TOOL_LTANK), B(TOOL_RCONDUIT), B(TOOL_ERPUMP), B(TOOL_ERLJUNCTION), B(TOOL_ERBCONDUIT), B(TOOL_ERLROUTER), B(TOOL_ERLCONTAINER), B(TOOL_ERLTANK)},
    [4] = {B(TOOL_NODE), B(TOOL_BIGNODE), B(TOOL_BATTERY), B(TOOL_BIGBATTERY), B(TOOL_GENERATOR), B(TOOL_STEAM),
           B(TOOL_SOLAR),
           B(TOOL_BIGSOLAR), B(TOOL_SURGETOWER), B(TOOL_DIFF), B(TOOL_RTG), B(TOOL_REACTOR), B(TOOL_IMPACT), B(TOOL_CONDENSER), B(TOOL_BEAMNODE), B(TOOL_EHEATER), B(TOOL_SLAGHEATER), B(TOOL_PHASEHEATER), B(TOOL_HEATREDIRECTOR), B(TOOL_SMALLREDIRECTOR), B(TOOL_HEATROUTER), B(TOOL_CHEMGEN), B(TOOL_PYROGEN), B(TOOL_FLUXGEN), B(TOOL_NEOGEN), B(TOOL_BEAMTOWER), B(TOOL_BEAMLINK), B(TOOL_THERMAL), B(TOOL_DIODE)}, [7] = {B(TOOL_FACTORY), B(TOOL_AIR), B(TOOL_ADDITIVE), B(TOOL_MULTI),
           B(TOOL_NAVAL), B(TOOL_EXPONENTIAL), B(TOOL_TETRATIVE), B(TOOL_TANKFAB), B(TOOL_SHIPFAB), B(TOOL_MECHFAB), B(TOOL_TANKREFAB), B(TOOL_MECHREFAB), B(TOOL_SHIPREFAB), B(TOOL_PRIMEREFAB), B(TOOL_TANKASSEMBLER), B(TOOL_SHIPASSEMBLER), B(TOOL_MECHASSEMBLER), B(TOOL_ASMMODULE)}, [8] = {B(TOOL_MENDER), B(TOOL_MENDPRO), B(TOOL_OVERDRIVE), B(TOOL_DOME), B(TOOL_FORCE), B(TOOL_REPAIR),
           B(TOOL_REPAIRTURRET), B(TOOL_MINE), B(TOOL_CONTAINER), B(TOOL_VAULT), B(TOOL_FOUNDATION), B(TOOL_NUCLEUS), B(TOOL_ADVPAD), B(TOOL_LANDPAD), B(TOOL_ACCELERATOR), B(TOOL_UNITTOWER), B(TOOL_REGEN), B(TOOL_BUILDTOWER), B(TOOL_SHOCKTOWER), B(TOOL_CITADEL), B(TOOL_ACROPOLIS)},
    [9] = {B(TOOL_MESSAGE), B(TOOL_SWITCH), B(TOOL_MICRO), B(TOOL_LOGIC), B(TOOL_HYPER), B(TOOL_MEMCELL), B(TOOL_MEMBANK), B(TOOL_DISPLAY), B(TOOL_BIGDISPLAY), B(TOOL_RMESSAGE)}};

static int categoryOf(int tool) {
    for (int c = 0; c < 10; c++)
        for (int i = 0; MENU[c][i]; i++) if (MENU[c][i] == B(tool)) return c;
    return 0;
}

// A block as on the map (box 0), or shrunk to fit a square of that side in the menus.
static void drawBlock(C2D_SpriteSheet sheet, int tool, float cx, float cy, float box) {
    static const int *const ART[TOOL_COUNT] = {SPR_CONVEYOR, SPR_DRILL, SPR_DUO, SPR_WALL, SPR_ROUTER,
        SPR_JUNCTION, SPR_BIGWALL, SPR_SCATTER, SPR_SCORCH, SPR_PRESS, SPR_PDRILL, SPR_NODE, SPR_GENERATOR, SPR_MENDER,
        SPR_PUMP, SPR_CONDUIT, SPR_LROUTER, SPR_LJUNCTION, SPR_STEAM, SPR_KILN, SPR_SMELTER, SPR_HAIL, SPR_SALVO, SPR_FACTORY,
        SPR_LDRILL, SPR_TIWALL, SPR_TIBIG, SPR_THWALL, SPR_THBIG, SPR_ARC, SPR_LANCER, SPR_RIPPLE, SPR_FUSE,
        SPR_AIR, SPR_ADDITIVE, SPR_MULTI, SPR_TICONVEYOR, SPR_BRIDGE, SPR_SORTER, SPR_INVSORTER, SPR_OVERFLOW,
        SPR_UNDERFLOW, SPR_DISTRIBUTOR, SPR_CONTAINER, SPR_VAULT, SPR_UNLOADER, SPR_BCONDUIT, SPR_BATTERY, SPR_BIGBATTERY,
        SPR_BIGNODE, SPR_SOLAR,
        SPR_WAVE, SPR_TSUNAMI, SPR_PARALLAX, SPR_SEGMENT, SPR_SWARMER, SPR_CYCLONE, SPR_SPECTRE, SPR_MELTDOWN, SPR_FORESHADOW, SPR_MINE, SPR_DOOR, SPR_BIGDOOR, SPR_SCWALL, SPR_SCBIG, SPR_PLWALL, SPR_PLBIG, SPR_SUWALL, SPR_SUBIG, SPR_PHWALL, SPR_PHBIG, SPR_MENDPRO, SPR_OVERDRIVE, SPR_DOME, SPR_FORCE, SPR_REPAIR, SPR_REPAIRTURRET, SPR_EXTRACTOR, SPR_COMPRESSOR, SPR_SURGE, SPR_WEAVER,
        SPR_PYRATITE, SPR_BLASTMIXER, SPR_CULTIVATOR, SPR_SPOREPRESS, SPR_CENTRIFUGE, SPR_MULTIPRESS, SPR_CRUCIBLE, SPR_PULVERIZER, SPR_MELTER, SPR_SEPARATOR, SPR_DISASSEMBLER, SPR_CRYOMIXER, SPR_INCINERATOR, SPR_RPUMP, SPR_IPUMP, SPR_WEXTRACTOR, SPR_LCONTAINER, SPR_LTANK, SPR_PCONDUIT, SPR_PLCONDUIT, SPR_PHCONDUIT, SPR_BLASTDRILL, SPR_PHBRIDGE, SPR_ARMORED, SPR_DIFF, SPR_RTG, SPR_REACTOR, SPR_IMPACT, SPR_BIGSOLAR, SPR_SURGETOWER, SPR_SCHUGE, SPR_SCGIANT, SPR_NAVAL, SPR_EXPONENTIAL, SPR_TETRATIVE, SPR_FOUNDATION, SPR_NUCLEUS, SPR_ADVPAD, SPR_LANDPAD, SPR_ACCELERATOR, SPR_MASSDRIVER, SPR_STACK, SPR_DUCT, SPR_DROUTER, SPR_DBRIDGE, SPR_DOVERFLOW, SPR_BORE, SPR_CRUSHER, SPR_CONDENSER, SPR_BEAMNODE, SPR_BEWALL, SPR_BEBIG, SPR_BREACH, SPR_ARCFURNACE, SPR_TANKFAB, SPR_RCONDUIT, SPR_VCONDENSER, SPR_IMPACTDRILL, SPR_TUWALL, SPR_TUBIG, SPR_DIFFUSE, SPR_SHIPFAB, SPR_MECHFAB, SPR_ELECTROLYZER, SPR_TANKREFAB, SPR_MECHREFAB, SPR_SHIPREFAB, SPR_ERPUMP, SPR_OXIDATION, SPR_EHEATER, SPR_SLAGHEATER, SPR_PHASEHEATER, SPR_HEATREDIRECTOR, SPR_SMALLREDIRECTOR, SPR_HEATROUTER, SPR_CARBIDE, SPR_SURGECRUCIBLE, SPR_PHASESYNTH, SPR_CONCENTRATOR, SPR_CYANOGEN, SPR_SUBLIMATE, SPR_TITAN, SPR_DISPERSE, SPR_AFFLICT, SPR_LUSTRE, SPR_SCATHE, SPR_SMITE, SPR_MALIGN, SPR_PRIMEREFAB, SPR_TANKASSEMBLER, SPR_SHIPASSEMBLER, SPR_MECHASSEMBLER, SPR_ASMMODULE, SPR_BLASTDOOR, SPR_ERSUWALL, SPR_ERSUBIG, SPR_SHIELDWALL, SPR_CAWALL, SPR_CABIG, SPR_ERLJUNCTION, SPR_ERBCONDUIT, SPR_ERLROUTER, SPR_ERLCONTAINER, SPR_ERLTANK, SPR_ERCONTAINER, SPR_ERVAULT, SPR_DUNLOADER, SPR_SLAGINCINERATOR, SPR_ADUCT, SPR_SURGEBELT, SPR_SURGEROUTER, SPR_DUNDERFLOW, SPR_LBORE, SPR_ERUPTION, SPR_LCRUSHER, SPR_CHEMGEN, SPR_PYROGEN, SPR_FLUXGEN, SPR_NEOGEN, SPR_BEAMTOWER, SPR_BEAMLINK, SPR_UNITTOWER, SPR_REGEN, SPR_BUILDTOWER, SPR_SHOCKTOWER, SPR_CITADEL, SPR_ACROPOLIS, SPR_PAYCONVEYOR, SPR_PAYROUTER, SPR_PAYDRIVER, SPR_LPAYDRIVER, SPR_LOADPAY, SPR_UNLOADPAY, SPR_CONSTRUCTOR, SPR_LCONSTRUCTOR, SPR_SDECONSTRUCTOR, SPR_DECONSTRUCTOR, SPR_CARGOLOADER, SPR_CARGOPOINT, SPR_THERMAL, SPR_DIODE, SPR_RADAR, SPR_MESSAGE, SPR_SWITCH, SPR_MICRO, SPR_LOGIC, SPR_HYPER, SPR_MEMCELL, SPR_MEMBANK, SPR_DISPLAY, SPR_BIGDISPLAY, SPR_RMESSAGE};
    int layers = isDrill(tool + 1) ? 3 : isTurret(tool + 1) && tool != TOOL_DUO ? 2
               : tool == TOOL_DUO || tool == TOOL_SCATTER || tool == TOOL_SCORCH
               || tool == TOOL_CONDUIT || tool == TOOL_LROUTER || tool == TOOL_HAIL || tool == TOOL_SALVO
               || tool == TOOL_REPAIR || tool == TOOL_REPAIRTURRET ? 2 : 1;
    float side = gameSize(tool) * TILE, scale = box && side > box ? box / side : 1;     // every layer alike
    for (int i = 0; i < layers; i++) {
        C2D_Image img = atlasImage(sheet, ART[tool][i]);
        C2D_DrawImageAt(img, cx - img.subtex->width * scale / 2, cy - img.subtex->height * scale / 2,
                        0.6f + i * 0.02f, NULL, scale, scale);
    }
}

static void blockIcon(C2D_SpriteSheet sheet, int tool, float cx, float cy) { drawBlock(sheet, tool, cx, cy, 0); }

static void blockThumb(C2D_SpriteSheet sheet, int tool, float cx, float cy, float box) {
    drawBlock(sheet, tool, cx, cy, box);
}

static const char *BLOCK_NAMES[2][TOOL_COUNT] = {{"Conveyor", "Mechanical Drill", "Duo", "Copper Wall", "Router",
    "Junction", "Large Copper Wall", "Scatter", "Scorch", "Graphite Press", "Pneumatic Drill",
    "Power Node", "Combustion Gen.", "Mender",
    "Mechanical Pump", "Conduit", "Liquid Router", "Liquid Junction", "Steam Generator", "Kiln", "Silicon Smelter", "Hail", "Salvo", "Ground Factory",
    "Laser Drill", "Titanium Wall", "Large Titanium Wall", "Thorium Wall", "Large Thorium Wall", "Arc", "Lancer",
    "Ripple", "Fuse", "Air Factory", "Additive Reconstr.", "Multiplic. Reconstr.",
    "Titanium Conveyor", "Bridge Conveyor", "Sorter", "Inverted Sorter", "Overflow Gate", "Underflow Gate", "Distributor",
    "Container", "Vault", "Unloader", "Bridge Conduit", "Battery", "Large Battery", "Large Power Node", "Solar Panel",
    "Wave", "Tsunami", "Parallax", "Segment", "Swarmer", "Cyclone", "Spectre", "Meltdown", "Foreshadow", "Shock Mine", "Door", "Large Door", "Scrap Wall", "Large Scrap Wall", "Plastanium Wall", "Large Plastanium Wall", "Surge Wall", "Large Surge Wall", "Phase Wall", "Large Phase Wall", "Mend Projector", "Overdrive Projector", "Overdrive Dome", "Force Projector", "Repair Point", "Repair Turret", "Oil Extractor", "Plastanium Compressor", "Surge Smelter", "Phase Weaver",
    "Pyratite Mixer", "Blast Mixer", "Cultivator", "Spore Press", "Coal Centrifuge", "Multi-Press", "Silicon Crucible", "Pulverizer", "Melter", "Separator", "Disassembler", "Cryofluid Mixer", "Incinerator", "Rotary Pump", "Impulse Pump", "Water Extractor", "Liquid Container", "Liquid Tank", "Pulse Conduit", "Plated Conduit", "Phase Conduit", "Airblast Drill", "Phase Conveyor", "Armored Conveyor", "Differential Generator", "RTG Generator", "Thorium Reactor", "Impact Reactor", "Large Solar Panel", "Surge Tower", "Huge Scrap Wall", "Gigantic Scrap Wall", "Naval Factory", "Exponential Reconstructor", "Tetrative Reconstructor", "Core: Foundation", "Core: Nucleus", "Launch Pad", "Landing Pad", "Interplanetary Accelerator", "Mass Driver", "Plastanium Conveyor", "Duct", "Duct Router", "Duct Bridge", "Overflow Duct", "Plasma Bore", "Cliff Crusher", "Turbine Condenser", "Beam Node", "Beryllium Wall", "Large Beryllium Wall", "Breach", "Silicon Arc Furnace", "Tank Fabricator", "Reinforced Conduit", "Vent Condenser", "Impact Drill", "Tungsten Wall", "Large Tungsten Wall", "Diffuse", "Ship Fabricator", "Mech Fabricator", "Electrolyzer", "Tank Refabricator", "Mech Refabricator", "Ship Refabricator", "Reinforced Pump", "Oxidation Chamber", "Electric Heater", "Slag Heater", "Phase Heater", "Heat Redirector", "Small Heat Redirector", "Heat Router", "Carbide Crucible", "Surge Crucible", "Phase Synthesizer", "Atmospheric Concentrator", "Cyanogen Synthesizer", "Sublimate", "Titan", "Disperse", "Afflict", "Lustre", "Scathe", "Smite", "Malign", "Prime Refabricator", "Tank Assembler", "Ship Assembler", "Mech Assembler", "Assembler Module", "Blast Door", "Reinforced Surge Wall", "Large Surge Wall", "Shielded Wall", "Carbide Wall", "Large Carbide Wall", "Reinforced Junction", "Reinforced Bridge", "Reinforced Router", "Reinforced Tank", "Large Reinforced Tank", "Reinforced Container", "Reinforced Vault", "Duct Unloader", "Slag Incinerator", "Armored Duct", "Surge Conveyor", "Surge Router", "Underflow Duct", "Large Plasma Bore", "Eruption Drill", "Large Cliff Crusher", "Combustion Chamber", "Pyrolysis Generator", "Flux Reactor", "Neoplasia Reactor", "Beam Tower", "Beam Link", "Unit Repair Tower", "Regen Projector", "Build Tower", "Shockwave Tower", "Citadel Core", "Acropolis Core", "Payload Conveyor", "Payload Router", "Payload Driver", "Large Payload Driver", "Payload Loader", "Payload Unloader", "Constructor", "Large Constructor", "Deconstructor", "Large Deconstructor", "Cargo Loader", "Cargo Unload Point", "Thermal Generator", "Diode", "Radar", "Message", "Switch", "Micro Processor", "Logic Processor", "Hyper Processor", "Memory Cell", "Memory Bank", "Logic Display", "Large Logic Display", "Reinforced Message"},
    {"Convoyeur", "Foreuse méca.", "Duo", "Mur de cuivre", "Routeur",
    "Jonction", "Grand mur", "Scatter", "Scorch", "Presse graphite", "Foreuse pneu.",
    "Nœud électrique", "Générateur", "Réparateur",
    "Pompe méca.", "Tuyau", "Routeur à eau", "Jonction à eau", "Gén. à vapeur", "Four", "Fonderie", "Hail", "Salvo", "Usine terrestre",
    "Foreuse laser", "Mur de titane", "Grand mur titane", "Mur de thorium", "Grand mur thorium", "Arc", "Lancer",
    "Ripple", "Fuse", "Usine aérienne", "Reconstr. additif", "Reconstr. multi.",
    "Convoyeur titane", "Pont", "Trieur", "Trieur inversé", "Trop-plein", "Sous-plein", "Distributeur",
    "Conteneur", "Coffre-fort", "Déchargeur", "Pont à eau", "Batterie", "Grande batterie", "Grand nœud", "Panneau solaire",
    "Vague", "Tsunami", "Parallaxe", "Segment", "Essaim", "Cyclone", "Spectre", "Fusion", "Présage", "Mine à arcs", "Porte", "Grande porte", "Mur de ferraille", "Grand mur ferraille", "Mur de plastanium", "Grand mur plastanium", "Mur superchargé", "Grand mur superchargé", "Mur phasé", "Grand mur phasé", "Projecteur soin", "Accélérateur", "Dôme accélérateur", "Champ de force", "Point de réparation", "Tourelle réparation", "Extracteur pétrole", "Compresseur plastanium", "Fonderie alliage", "Tisseuse de phase",
    "Mélangeur pyratite", "Mélangeur explosif", "Cultivateur", "Presse à spores", "Centrifugeuse", "Presse multiple", "Creuset à silicium", "Pulvérisateur", "Fonderie scories", "Séparateur", "Désassembleur", "Mélangeur cryofluide", "Incinérateur", "Pompe rotative", "Pompe à impulsions", "Extracteur d'eau", "Conteneur liquide", "Réservoir", "Conduit à impulsions", "Conduit blindé", "Conduit phasé", "Foreuse à souffle", "Pont phasé", "Convoyeur blindé", "Générateur différentiel", "Générateur RTG", "Réacteur au thorium", "Réacteur à impact", "Grand panneau solaire", "Tour à surtension", "Très grand mur ferraille", "Mur ferraille géant", "Usine navale", "Reconstructeur exponentiel", "Reconstructeur tétratif", "Noyau : Fondation", "Noyau : Épicentre", "Rampe de lancement", "Aire d'atterrissage", "Accélérateur interplanétaire", "Catapulte électromagnétique", "Convoyeur au plastanium", "Conduit", "Routeur de conduit", "Pont de conduit", "Conduit à débordement", "Foreuse à plasma", "Broyeur de falaise", "Condenseur à turbine", "Transmetteur à faisceau", "Mur en béryllium", "Grand mur en béryllium", "Brèche", "Four à arc", "Fabricateur de chars", "Conduit renforcé", "Condenseur d'évent", "Foreuse à impact", "Mur en tungstène", "Grand mur en tungstène", "Diffuseur", "Fabricateur de vaisseaux", "Fabricateur de robots", "Électrolyseur", "Refabricateur de chars", "Refabricateur de robots", "Refabricateur de vaisseaux", "Pompe renforcée", "Chambre d'oxydation", "Chauffage électrique", "Chauffage à scories", "Chauffage à phase", "Conducteur de chaleur", "Petit conducteur de chaleur", "Routeur de chaleur", "Creuset à carbure", "Creuset à surtension", "Synthétiseur de phase", "Concentrateur atmosphérique", "Synthétiseur de cyanogène", "Sublimate", "Titan", "Disperse", "Afflict", "Lustre", "Scathe", "Smite", "Malign", "Refabricateur primaire", "Assembleur de chars", "Assembleur de vaisseaux", "Assembleur de robots", "Module d'assemblage", "Porte blindée", "Mur à surtension renforcé", "Grand mur à surtension renforcé", "Mur à bouclier", "Mur de carbure", "Grand mur de carbure", "Jonction renforcée", "Pont renforcé", "Routeur renforcé", "Réservoir renforcé", "Grand réservoir renforcé", "Conteneur renforcé", "Coffre renforcé", "Déchargeur de conduit", "Incinérateur à scories", "Conduit blindé", "Convoyeur à surtension", "Routeur à surtension", "Sous-déversoir", "Grande foreuse à plasma", "Foreuse à éruption", "Grand broyeur de falaise", "Chambre de combustion", "Générateur à pyrolyse", "Réacteur à flux", "Réacteur néoplasique", "Tour à faisceaux", "Liaison à faisceau", "Tour de réparation", "Projecteur régénérant", "Tour de construction", "Tour à onde de choc", "Noyau citadelle", "Noyau acropole", "Convoyeur de charges", "Routeur de charges", "Catapulte de charges", "Grande catapulte", "Chargeur de charges", "Déchargeur de charges", "Constructeur", "Grand constructeur", "Déconstructeur", "Grand déconstructeur", "Chargeur de fret", "Point de déchargement", "Générateur thermique", "Diode", "Radar", "Bloc de Message", "Interrupteur", "Micro Processeur", "Processeur", "Hyper Processeur", "Cellule de mémoire", "Banque de mémoire", "Écran", "Grand Écran", "Message Renforcé"}};


// "85 [copper] 45 [lead]": each resource of a cost, red when there is not enough of it.
static void drawCost(C2D_SpriteSheet sheet, float x, float y, const int *cost, const int *have, int perRow) {
    int shown = 0;
    float left = x;
    for (int i = 1; i < ITEM_COUNT; i++) {
        if (!cost[i]) continue;
        char line[24];
        snprintf(line, sizeof line, "%d/%d", have[i], cost[i]);
        sprite(sheet, SPR_ITEM[i - 1], x + 5, y + 8, 0, 0.7f, NULL);
        text(x + 12, y, 0.4f, have[i] >= cost[i] ? C2D_Color32(150, 150, 150, 255) : C2D_Color32(230, 80, 80, 255), line);
        x += 62;
        if (++shown % perRow == 0) { x = left; y += 11; }
    }
}

#include "info.inc"


// The block under the drone, or -1: its tool, and its anchor.
static int hovered(int *anchorCell) {
    int x = (int)game.drone.x, y = (int)game.drone.y;
    if (game.drone.respawn || x < 0 || y < 0 || x >= game.w || y >= game.h) return -1;
    int kind = game.kind[y * game.w + x];
    if (kind == CELL_EMPTY) return -1;
    for (int ay = y; ay < y + 6 && ay < game.h; ay++)       // the anchor is the bottom-left tile
        for (int ax = x; ax > x - 6 && ax >= 0; ax--) {
            int size = gameSize(kind - 1), at = ay * game.w + ax;
            if (game.kind[at] == kind && ax + size > x && ay - size < y && ax <= x && ay >= y
                    && game.index[at] == game.index[y * game.w + x]) {
                if (ax > 0 && game.kind[at - 1] == kind && game.index[at - 1] == game.index[at]) continue;
                if (ay + 1 < game.h && game.kind[at + game.w] == kind && game.index[at + game.w] == game.index[at]) continue;
                if (anchorCell) *anchorCell = at;
                return kind - 1;
            }
        }
    return -1;
}

static const char *const ITEM_TITLES[2][ITEM_COUNT] = {
    {"", "Copper", "Lead", "Sand", "Coal", "Scrap", "Graphite", "Metaglass", "Silicon", "Titanium", "Thorium", "Plastanium",
     "Phase fabric", "Surge alloy", "Pyratite", "Blast compound", "Spore pod", "Beryllium", "Tungsten", "Oxide", "Carbide"},
    {"", "Cuivre", "Plomb", "Sable", "Charbon", "Ferraille", "Graphite", "Verre blindé", "Silicium", "Titane", "Thorium", "Plastanium",
     "Tissu phasé", "Alliage superchargé", "Pyratite", "Explosif", "Spores", "Béryllium", "Tungstène", "Oxyde", "Carbure"}};
static const char *const FLUID_TITLES[2][FLUID_COUNT] = {
    {"", "Water", "Oil", "Slag", "Cryofluid", "Hydrogen", "Ozone", "Cyanogen", "Nitrogen", "Arkycite"},
    {"", "Eau", "Pétrole", "Scories", "Cryofluide", "Hydrogène", "Ozone", "Cyanogène", "Azote", "Arkycite"}};

// One item and how many, two to a row.
static void heldItem(C2D_SpriteSheet sheet, int item, int count, int *shown) {
    if (*shown >= 10) return;
    float x = PANEL_X + 16 + (*shown % 2) * 80, y = 92 + (*shown / 2) * 16;
    char line[16];
    snprintf(line, sizeof line, "%d", count);
    sprite(sheet, SPR_ITEM[item - 1], x, y, 0, 0.7f, NULL);
    text(x + 10, y - 7, 0.42f, WHITE, line);
    (*shown)++;
}

// What the drone is flying over: the block, its state and what it holds; else the ground.
static void drawHovered(C2D_SpriteSheet sheet) {
    char line[64];
    pane(PANEL_X, 2, 170, 186);
    int cell = 0, tool = hovered(&cell);
    if (tool < 0) {
        int x = (int)game.drone.x, y = (int)game.drone.y;
        uint8_t t = x >= 0 && y >= 0 && x < game.w && y < game.h ? game.tiles[y * game.w + x] : 0;
        if (gameCoreAt(&game, x, y)) {                                   // the core is not a block of the grid
            text(PANEL_X + 10, 12, 0.45f, ACCENT, L("Core", "Noyau"));
            snprintf(line, sizeof line, L("Health %d/%d", "Vie %d/%d"), (int)game.coreHealth, (int)gameCoreMax(&game));
            text(PANEL_X + 10, 40, 0.42f, WHITE, line);
            return;
        }
        if (tileOre(t)) {
            sprite(sheet, SPR_ITEM[tileOre(t) - 1], PANEL_X + 16, 20, 0, 0.7f, NULL);
            text(PANEL_X + 32, 12, 0.45f, WHITE, ITEM_TITLES[settings.french][tileOre(t)]);
        } else text(PANEL_X + 10, 12, 0.45f, WHITE, (t & TILE_ITEM) == TILE_VENT ? L("Steam vent", "Évent à vapeur") : L("Ground", "Sol"));
        text(PANEL_X + 10, 40, 0.4f, GRAY, L("Fly over a block\nto see it here.", "Survole un bloc\npour le voir ici."));
        return;
    }
    int kind = tool + 1, index = game.index[cell];
    blockThumb(sheet, tool, PANEL_X + 22, 24, 34);
    text(PANEL_X + 156, 6, 0.45f, ACCENT, "?");            // the block's card
    text(PANEL_X + 44, 6, 0.42f, WHITE, BLOCK_NAMES[settings.french][tool]);
    int belt = isBelt(kind);
    bool drill = !belt && tool >= 0 && (kind == CELL_DRILL || kind == CELL_PDRILL || kind == CELL_LDRILL || kind == CELL_BLASTDRILL);
    float hurt = belt || drill ? 0 : game.damage[cell];
    float health = BLOCKS[tool].health;
    snprintf(line, sizeof line, L("Health %d/%d", "Vie %d/%d"), (int)(health - hurt > 0 ? health - hurt : 0), (int)health);
    text(PANEL_X + 44, 22, 0.4f, GRAY, line);
    C2D_DrawRectSolid(PANEL_X + 44, 38, 0.6f, 116, 3, C2D_Color32(60, 60, 60, 255));
    C2D_DrawRectSolid(PANEL_X + 44, 38, 0.65f, 116 * clampf(1 - hurt / health, 0, 1), 3, C2D_Color32(130, 220, 130, 255));
    if (game.todo[cell]) {
        text(PANEL_X + 10, 52, 0.42f, ACCENT, game.removing[cell] ? L("Being removed", "En démolition") : L("Being built", "En construction"));
        return;
    }
    int shown = 0;
    if (kind == CELL_MESSAGE || kind == CELL_RMESSAGE) {
        const Message *m = gameMessage(&game, cell);
        if (m) text(PANEL_X + 10, 52, 0.4f, WHITE, m->text);
    }
    if (belt) {
        const Conveyor *c = &game.conveyors[index];
        int count[ITEM_COUNT] = {0};
        for (int k = 0; k < c->count; k++) count[c->item[k]]++;
        for (int i = 1; i < ITEM_COUNT; i++) if (count[i]) heldItem(sheet, i, count[i], &shown);
    } else if (drill) {
        const Drill *d = &game.drills[index];
        if (d->item) heldItem(sheet, d->item, d->stored, &shown);
    } else {
        const Defense *d = &game.defenses[index];
        for (int i = 1; i < ITEM_COUNT; i++) if (d->held[i]) heldItem(sheet, i, d->held[i], &shown);
        bool fed = categoryOf(tool) == 0 || kind == CELL_GENERATOR || kind == CELL_STEAM || kind == CELL_PRESS;
        if (fed && d->ammo > 0) {
            snprintf(line, sizeof line, kind == CELL_GENERATOR || kind == CELL_STEAM || kind == CELL_PRESS
                     ? L("Fuel: %d", "Combustible : %d") : L("Ammo: %d", "Munitions : %d"), d->ammo);
            text(PANEL_X + 10, 52, 0.42f, WHITE, line);
        }
        if (game.liquid[cell] >= 0.5f && game.fluid[cell] > FLUID_NONE && game.fluid[cell] < FLUID_COUNT) {
            C2D_DrawCircleSolid(PANEL_X + 14, 72, 0.7f, 5, liquidColor(game.fluid[cell], 255));
            snprintf(line, sizeof line, "%s %d", FLUID_TITLES[settings.french][game.fluid[cell]], (int)game.liquid[cell]);
            text(PANEL_X + 24, 65, 0.42f, WHITE, line);
        }
    }
    if (!shown && belt) text(PANEL_X + 10, 52, 0.42f, GRAY, L("Empty", "Vide"));
}

// While building: the block in hand, so that look-alikes can be told apart.
static void drawChosen(C2D_SpriteSheet sheet, int tool) {
    char line[64];
    pane(PANEL_X, 2, 170, 186);
    blockThumb(sheet, tool, PANEL_X + 22, 24, 34);
    wrapped(PANEL_X + 44, 8, 0.45f, ACCENT, BLOCK_NAMES[settings.french][tool], 122);
    int size = gameSize(tool);
    snprintf(line, sizeof line, L("Size %dx%d", "Taille %dx%d"), size, size);
    text(PANEL_X + 10, 46, 0.4f, GRAY, line);
    drawCost(sheet, PANEL_X + 10, 60, BLOCKS[tool].cost, game.inventory, 2);    // two fit in the frame
    int parts = 0;
    for (int i = 1; i < ITEM_COUNT; i++) parts += BLOCKS[tool].cost[i] != 0;
    wrapped(PANEL_X + 10, 68 + (parts + 1) / 2 * 11, 0.38f, WHITE, BLOCK_INFO[settings.french][tool], 154);
}

static void drawMenu(C2D_SpriteSheet sheet, bool paused, int chosen) {
    char line[64];

    // wave panel, with pause and "next wave" buttons
    pane(2, 2, 144, 42);
    sprite(sheet, SPR_ICON[paused ? 0 : 1], 16, 23, 0, 0.6f, NULL);
    bool timed = SECTORS[game.sector].timed || game.invaded;
    if (!timed) snprintf(line, sizeof line, L("Enemy cores %d", "Noyaux ennemis %d"), game.coreCount);
    else if (SECTORS[game.sector].attack && !game.invaded) snprintf(line, sizeof line, L("Wave %d  Cores %d", "Vague %d  Noyaux %d"), game.wave, game.coreCount);
    else snprintf(line, sizeof line, L("Wave %d/%d", "Vague %d/%d"), game.wave, game.lastWave);
    text(32, 7, 0.45f, ACCENT, line);
    int seconds = game.waveTimer / 60;
    if (gameTutorialCalm(&game)) snprintf(line, sizeof line, "%s", L("tutorial", "tutoriel"));
    else if (!timed) snprintf(line, sizeof line, "%d u.  %s %d", game.allyCount, L("enemies", "ennemis"), game.unitCount);
    else if (game.allyCount)                                  // your units and their order (B)
        snprintf(line, sizeof line, "%d:%02d  %d u. %s", seconds / 60, seconds % 60, game.allyCount,
                 SECTORS[game.sector].attack && !game.invaded ? L("attack", "attaque") : L("guard", "garde"));
    else if (game.wave < game.lastWave) snprintf(line, sizeof line, L("in %d:%02d", "dans %d:%02d"), seconds / 60, seconds % 60);
    else snprintf(line, sizeof line, L("enemies: %d", "ennemis : %d"), game.unitCount);
    text(32, 24, 0.45f, WHITE, line);
    if (timed) sprite(sheet, SPR_ICON[0], 130, 23, 0, 0.6f, NULL);    // the next wave, now

    // core items and health bars
    pane(2, 46, 144, 50);
    int shown = 0;
    for (int i = 1; i < ITEM_COUNT; i++) {
        if (i != ITEM_COPPER && !game.inventory[i]) continue;
        float x = 9 + (shown % 4) * 35, y = 51 + (shown / 4) * 8;
        sprite(sheet, SPR_ITEM[i - 1], x, y, 0, 0.6f, NULL);
        snprintf(line, sizeof line, "%d", game.inventory[i]);
        text(x + 5, y - 6, 0.36f, WHITE, line);
        shown++;
    }
    C2D_DrawRectSolid(8, 85, 0.6f, 132 * game.coreHealth / gameCoreMax(&game), 4, C2D_Color32(255, 165, 80, 255));
    C2D_DrawRectSolid(8, 91, 0.6f, 132 * (game.drone.respawn ? 0 : game.drone.hp) / 150.0f, 3,
                      C2D_Color32(240, 90, 90, 255));

    if (chosen >= 0) drawChosen(sheet, chosen);
    else drawHovered(sheet);
    pane(PANEL_X + 2, 192, 68, 42);
    frameRect(PANEL_X + 2, 192, 68, 42, ACCENT);
    text(PANEL_X + 8, 198, 0.45f, ACCENT, L("Build", "Bâtir"));
    text(PANEL_X + 8, 214, 0.45f, ACCENT, L("(R)", "(R)"));
    pane(PANEL_X + 72, 192, 40, 42);                      // tech tree
    sprite(sheet, SPR_ICON[3], PANEL_X + 92, 213, 0, 0.6f, NULL);
}

// Returns false when the touch was not on a button.
static bool touchMenu(int px, int py, bool *paused) {
    if (py < 44 && px < 40) { *paused = !*paused; return true; }
    if (py < 44 && px > 108 && px < PANEL_X) { if (!*paused) gameCallWave(&game); return true; }
    return false;
}

static float mapLeft(float scale) { return MAP_X + (MAP_SIZE - mapW * scale) / 2; }
static float mapTop(float scale) { return MAP_Y + (MAP_SIZE - mapH * scale) / 2; }

static void drawMinimap(C2D_SpriteSheet mini, float scale, float camX, float camY, int viewH) {
    pane(MAP_X - 2, MAP_Y - 2, MAP_SIZE + 4, MAP_SIZE + 4);
    float left = mapLeft(scale), top = mapTop(scale);
    C2D_Image image = C2D_SpriteSheetGetImage(mini, 0);
    float per = (float)mapW / image.subtex->width;       // tiles to a pixel of it
    C2D_DrawImageAt(image, left, top, 0.6f, NULL, scale * per, scale * per);
    u32 shade = C2D_Color32(0, 0, 0, 220);                // the part of the map not yet in play
    float ax = game.areaX0 * scale, ay = game.areaY0 * scale, bx = game.areaX1 * scale, by = game.areaY1 * scale;
    if (ay > 0) C2D_DrawRectSolid(left, top, 0.65f, mapW * scale, ay, shade);
    if (game.areaY1 < mapH) C2D_DrawRectSolid(left, top + by, 0.65f, mapW * scale, mapH * scale - by, shade);
    if (ax > 0) C2D_DrawRectSolid(left, top + ay, 0.65f, ax, by - ay, shade);
    if (game.areaX1 < mapW) C2D_DrawRectSolid(left + bx, top + ay, 0.65f, mapW * scale - bx, by - ay, shade);
    for (int i = 0; i < game.coreCount; i++) if (gameInArea(&game, game.cores[i][0], game.cores[i][1]) && gameSeen(&game, game.cores[i][0], game.cores[i][1]))
        C2D_DrawCircleSolid(left + game.cores[i][0] * scale, top + game.cores[i][1] * scale, 0.7f, 3,
                            C2D_Color32(240, 70, 70, 255));
    float rx = left + camX / TILE * scale, ry = top + camY / TILE * scale;
    float rw = viewW / TILE * scale, rh = viewH / TILE * scale;
    C2D_DrawRectSolid(rx, ry, 0.7f, rw, 1, ACCENT);
    C2D_DrawRectSolid(rx, ry + rh, 0.7f, rw, 1, ACCENT);
    C2D_DrawRectSolid(rx, ry, 0.7f, 1, rh, ACCENT);
    C2D_DrawRectSolid(rx + rw, ry, 0.7f, 1, rh + 1, ACCENT);
    for (int i = 0; i < spawnCount; i++) if (gameInArea(&game, spawns[i][0], spawns[i][1]))
        C2D_DrawRectSolid(left + spawns[i][0] * scale - 2, top + spawns[i][1] * scale - 2, 0.75f, 5, 5,
                          C2D_Color32(230, 60, 60, 255));
    C2D_DrawRectSolid(left + coreX * scale - 2, top + coreY * scale - 2, 0.75f, 4, 4, ACCENT);
    for (int y = 0; y < mapH; y += 8)                     // the unexplored, coarsely
        for (int x = 0; x < mapW; x += 8)
            if (!gameSeen(&game, x + 4 < mapW ? x + 4 : x, y + 4 < mapH ? y + 4 : y))
                C2D_DrawRectSolid(left + x * scale, top + y * scale, 0.66f, (x + 8 < mapW ? 8 : mapW - x) * scale + 0.7f, (y + 8 < mapH ? 8 : mapH - y) * scale + 0.7f, C2D_Color32(0, 0, 0, 255));
    for (int i = 0; i < game.unitCount; i++) if (gameSighted(&game, (int)game.units[i].x, (int)game.units[i].y))
        C2D_DrawRectSolid(left + game.units[i].x * scale - 1, top + game.units[i].y * scale - 1,
                          0.8f, 2, 2, C2D_Color32(255, 40, 40, 255));
}

// ---- touch build mode: the map is on the touch screen, with a toolbar under it
#define BAR_Y 204
#define SLOT 40
#define RECENT 5
#define PAL_X 20
#define PAL_Y 40
static int recent[RECENT] = {TOOL_CONVEYOR, TOOL_DRILL, TOOL_DUO, TOOL_WALL, TOOL_ROUTER};

// Keep the chosen block in the bar, replacing the oldest one.
static void remember(int tool) {
    for (int i = 0; i < RECENT; i++) if (recent[i] == tool) return;
    for (int i = RECENT - 1; i > 0; i--) recent[i] = recent[i - 1];
    recent[0] = tool;
}

// The bar and the chosen block start with the planet's own.
static int planetBar(void) {
    static const int HOME[RECENT] = {TOOL_CONVEYOR, TOOL_DRILL, TOOL_DUO, TOOL_WALL, TOOL_ROUTER},
                     EREKIR[RECENT] = {TOOL_DUCT, TOOL_BORE, TOOL_CONDENSER, TOOL_BEAMNODE, TOOL_BREACH};
    memcpy(recent, SECTORS[game.sector].planet ? EREKIR : HOME, sizeof recent);
    return recent[0];
}

// Command mode's bar, under the map.
static void drawCommandBar(C2D_SpriteSheet sheet_icons, bool paused) {
    char line[32];
    C2D_DrawRectSolid(0, BAR_Y, 0.5f, 320, 240 - BAR_Y, C2D_Color32(14, 14, 16, 255));
    snprintf(line, sizeof line, "%d/%d u.", gameSelected(&game), game.allyCount);
    text(6, BAR_Y + 11, 0.45f, ACCENT, line);
    const char *name[6] = {L("All", "Toutes"), L("Free", "Libres"), L("Load", "Charger"), L("Drop", "Poser"),
                           L("Boost", "Voler"), L("Back", "Retour")};
    bool carry = false, boost = false;                   // only what the chosen units can do
    for (int i = 0; i < game.allyCount; i++) {
        carry = carry || (game.chosen[i] && gameCanCarry(game.allies[i].type));
        boost = boost || (game.chosen[i] && gameCanBoost(game.allies[i].type));
    }
    for (int k = 0; k < 6; k++) {
        if ((k == 2 || k == 3) ? !carry : k == 4 && !boost) continue;
        pane(56 + 44 * k, BAR_Y + 2, 43, 32);
        text(59 + 44 * k, BAR_Y + 11, 0.36f, WHITE, name[k]);
    }
    pane(2, 2, 34, 30);                                   // pause, top left
    sprite(sheet_icons, SPR_ICON[paused ? 0 : 1], 19, 17, 0, 0.6f, NULL);
}

#include "schematics_ui.inc"
#include "logic_ui.inc"

// The pictures a display's draw image paints, read once from the game's files.
static uint16_t *icons;
static int iconCount[4];
static const uint16_t *iconFor(int type, int id) {
    int group = type == V_ITEM ? 0 : type == V_FLUID ? 1 : type == V_UNITTYPE ? 2 : type == V_BLOCK ? 3 : -1;
    if (group < 2 && group >= 0) id--;                        // items and fluids count from one
    if (!icons || group < 0 || id < 0 || id >= iconCount[group]) return NULL;
    for (int i = 0; i < group; i++) id += iconCount[i];
    return icons + id * ICON_SIDE * ICON_SIDE;
}
static void loadIcons(void) {
    FILE *f = fopen("romfs:/logic_icons.bin", "rb");
    if (!f) return;
    uint16_t counts[4];
    if (fread(counts, sizeof counts, 1, f) == 1) {
        size_t total = 0;
        for (int i = 0; i < 4; i++) total += iconCount[i] = counts[i];
        icons = malloc(total * ICON_SIDE * ICON_SIDE * 2);
        if (icons && fread(icons, ICON_SIDE * ICON_SIDE * 2, total, f) != total) { free(icons); icons = NULL; }
    }
    fclose(f);
    gameSetIcons(iconFor);
}

static void drawToolbar(C2D_SpriteSheet sheet, int tool, bool erasing, int dir, bool paused, bool palette, int tab) {
    static const float TURN[4] = {0, (float)M_PI / 2, (float)M_PI, -(float)M_PI / 2};
    C2D_DrawRectSolid(0, BAR_Y, 0.5f, 320, 240 - BAR_Y, C2D_Color32(14, 14, 16, 255));
    text(4, BAR_Y + 11, 0.4f, ACCENT, L("Blocks", "Blocs"));
    if (palette) frameRect(2, BAR_Y + 1, SLOT - 4, 34, ACCENT);
    for (int i = 0; i < RECENT; i++) {
        if (!(bitHas(&game.unlocked, recent[i]))) continue;
        blockThumb(sheet, recent[i], (i + 1) * SLOT + SLOT / 2, BAR_Y + 18, 28);
        if (!erasing && recent[i] == tool) frameRect((i + 1) * SLOT + 3, BAR_Y + 1, SLOT - 6, 34, ACCENT);
    }
    text(6 * SLOT + 15, BAR_Y + 9, 0.55f, C2D_Color32(240, 90, 90, 255), "X");
    if (erasing) frameRect(6 * SLOT + 3, BAR_Y + 1, SLOT - 6, 34, ACCENT);
    text(7 * SLOT + 7, BAR_Y + 11, 0.4f, WHITE, L("Back", "Retour"));
    pane(2, 2, 34, 30);                                   // pause, top left
    sprite(sheet, SPR_ICON[paused ? 0 : 1], 19, 17, 0, 0.6f, NULL);
    pane(284, 2, 34, 30);                                 // conveyor direction, top right
    sprite(sheet, SECTORS[game.sector].planet ? SPR_DUCT[0] : SPR_CONVEYOR[0], 301, 17, TURN[dir], 0.6f, NULL);
    if (!palette) {
        pane(232, 2, 48, 30);                             // schematics
        text(236, 10, 0.36f, WHITE, L("Schem.", "Schémas"));
        return;
    }

    pane(PAL_X - 6, PAL_Y - 6, PALETTE_COLS * CELL + 2 * CELL + 12, PALETTE_ROWS * CELL + 12);
    for (int i = 0; MENU[tab][i]; i++) {
        float x = PAL_X + (i % PALETTE_COLS) * CELL, y = PAL_Y + (i / PALETTE_COLS) * CELL;
        if (!(bitHas(&game.unlocked, MENU[tab][i] - 1))) continue;
        blockThumb(sheet, MENU[tab][i] - 1, x + CELL / 2, y + CELL / 2, CELL - 4);
        if (MENU[tab][i] == B(tool)) frameRect(x, y, CELL, CELL, ACCENT);
    }
    for (int i = 0; i < 10; i++) {
        float x = PAL_X + PALETTE_COLS * CELL + (i % 2) * CELL, y = PAL_Y + (i / 2) * CELL;
        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint, C2D_Color32(80, 80, 80, 255), 0.75f);
        sprite(sheet, SPR_CATEGORY[i], x + CELL / 2, y + CELL / 2, 0, 0.6f, MENU[i][0] ? NULL : &tint);
        if (i == tab) frameRect(x, y, CELL, CELL, ACCENT);
    }
}

// A touch while the palette is open: change category, pick a block, or close it.
static void touchPalette(int px, int py, int *tool, int *tab, bool *erasing, bool *palette) {
    int gridRight = PAL_X + PALETTE_COLS * CELL;
    if (px >= PAL_X && py >= PAL_Y && py < PAL_Y + PALETTE_ROWS * CELL && px < gridRight + 2 * CELL) {
        int row = (py - PAL_Y) / CELL;
        if (px >= gridRight) {
            int category = row * 2 + (px - gridRight) / CELL;
            if (MENU[category][0]) *tab = category;
        } else {
            int block = MENU[*tab][row * PALETTE_COLS + (px - PAL_X) / CELL] - 1;
            if (block >= 0 && (bitHas(&game.unlocked, block))) { *tool = block; *erasing = false; *palette = false; remember(block); }
        }
    } else *palette = false;
}

// ---- the item of a sorter or an unloader, and what a store holds: a window over the map while building
#define PICK_X 40
#define PICK_Y 56

static bool isWindow(int x, int y) {
    if (x < 0 || y < 0 || x >= game.w || y >= game.h) return false;
    int kind = game.kind[y * game.w + x];
    if (kind == CELL_DOOR || kind == CELL_BIGDOOR || kind == CELL_BLASTDOOR) return false;
    return gameConfigurable(&game, x, y) || kind == CELL_CONTAINER || kind == CELL_VAULT || kind == CELL_ERCONTAINER || kind == CELL_ERVAULT;
}

static void drawPicker(C2D_SpriteSheet sheet, int cell) {
    int x = cell % game.w, y = cell / game.w, kind = game.kind[cell];
    const Defense *d = &game.defenses[game.index[cell]];
    bool choose = gameConfigurable(&game, x, y);
    pane(PICK_X, PICK_Y, 240, 128);
    text(PICK_X + 10, PICK_Y + 6, 0.43f, ACCENT, BLOCK_NAMES[settings.french][kind - 1]);
    for (int i = 0; i < factoryChoices(kind); i++) {        // a factory: which unit
        const UnitPlan *p = &PLANS[factoryPlan(&game, d) - d->ammo % factoryChoices(kind) + i];
        float cx = PICK_X + 40 + i * 70, cy = PICK_Y + 60;
        sprite(sheet, SPR_UNIT[p->to], cx, cy, -(float)M_PI / 2, 0.7f, NULL);
        text(cx - 22, cy + 22, 0.4f, WHITE, UNIT_NAME[p->to]);
        if (d->ammo == i) frameRect(cx - 20, cy - 20, 40, 40, ACCENT);
    }
    for (int i = 0; i < gameBuildChoices(kind); i++) {       // a constructor: which block
        float cx = PICK_X + 20 + i % 6 * 40, cy = PICK_Y + 40 + i / 6 * 40;
        blockIcon(sheet, gameBuildChoice(kind, i), cx, cy);
        if (d->ammo == i) frameRect(cx - 18, cy - 18, 36, 36, ACCENT);
    }
    for (int item = 1; !factoryChoices(kind) && !gameBuildChoices(kind) && item <= ITEM_COUNT; item++) {
        float cx = PICK_X + 20 + (item - 1) % 6 * 40, cy = PICK_Y + 36 + (item - 1) / 6 * 34;
        if (item == ITEM_COUNT) {
            if (choose) text(cx - 6, cy - 9, 0.55f, C2D_Color32(240, 90, 90, 255), "X");     // no item
        } else {
            sprite(sheet, SPR_ITEM[item - 1], cx, cy, 0, 0.7f, NULL);
            if (!choose) {
                char count[12];
                snprintf(count, sizeof count, "%d", gameStored(&game, d, item));
                text(cx - 10, cy + 8, 0.36f, WHITE, count);
            }
        }
        if (choose && (kind == CELL_CARGOPOINT ? d->item : d->ammo) == (item == ITEM_COUNT ? 0 : item)) frameRect(cx - 14, cy - 14, 28, 28, ACCENT);
    }
}

// A touch while the window is open: pick an item, or close it.
static int touchPicker(int px, int py, int cell) {
    int x = cell % game.w, y = cell / game.w;
    int column = (px - PICK_X) / 40, row = (py - PICK_Y - 19) / 34;
    if (!gameConfigurable(&game, x, y) || px < PICK_X || py < PICK_Y + 19 || column > 5 || row > 2) return -1;
    int choices = factoryChoices(game.kind[cell]);
    if (choices) {
        int i = (px - PICK_X - 5) / 70;
        if (i >= choices) return cell;
        gameConfigure(&game, x, y, i);
        return -1;
    }
    if (gameBuildChoices(game.kind[cell])) {
        int i = (py - PICK_Y - 20) / 40 * 6 + column;
        if (i >= gameBuildChoices(game.kind[cell])) return cell;
        gameConfigure(&game, x, y, i);
        return -1;
    }
    int item = row * 6 + column + 1;
    if (item > ITEM_COUNT) return cell;
    gameConfigure(&game, x, y, item == ITEM_COUNT ? 0 : item);
    return -1;
}

// ---- sectors and saved games, on the SD card
static Progress progress;
static bool banked;                   // this game's resources already added to the reserve

// Each planet keeps its own reserve.
static int *reserveHere(void) { return progress.reserve[SECTORS[game.sector].planet]; }
static int *reserveFor(int tool) { return progress.reserve[EREKIR_BLOCK[tool]]; }
static C2D_SpriteSheet mini;

static void savePath(char *path, size_t size, int sector) { snprintf(path, size, "%s/save%d.bin", saveDir(), sector); }

static void basePath(char *path, size_t size, int sector) { snprintf(path, size, "%s/base%d.bin", saveDir(), sector); }

// Which sectors have a game saved: asked of the card once, as the planet asks at every frame.
static signed char saved[SECTOR_COUNT];                  // 0: not known, 1: yes, -1: no
static void savesChanged(void) { memset(saved, 0, sizeof saved); }
static bool hasSave(int sector) {
    if (!saved[sector]) {
        char path[64];
        savePath(path, sizeof path, sector);
        FILE *f = fopen(path, "rb");
        saved[sector] = f && gameSaveUsable(f) ? 1 : -1;
        if (f) fclose(f);
    }
    return saved[sector] > 0;
}

// In test mode everything is researched and the reserve is full.
static void testProgress(void) {
    if (!settings.test) return;
    for (int t = 0; t < TOOL_COUNT; t++) bitSet(&progress.researched, t);
    for (int i = 1; i < ITEM_COUNT; i++) progress.reserve[0][i] = progress.reserve[1][i] = 100000;
}

static void readProgress(void) {
    char path[64];
    snprintf(path, sizeof path, "%s/progress.bin", saveDir());
    memset(&progress, 0, sizeof progress);
    gameStartResearch(&progress);
    FILE *f = fopen(path, "rb");
    if (f) {
        if (!progressRead(&progress, f)) memset(&progress, 0, sizeof progress);
        gameStartResearch(&progress);
        fclose(f);
    }
    testProgress();
}

static void writeProgress(void) {
    char path[64];
    snprintf(path, sizeof path, "%s/progress.bin", saveDir());
    FILE *f = fopen(path, "wb");
    if (f) { progressWrite(&progress, f); fclose(f); }
}

// A full core that does not fall, for trying things out.
static void testRefill(void) {
    if (!settings.test) return;
    for (int i = 1; i < ITEM_COUNT; i++) game.inventory[i] = gameCoreCapacity(&game);
    game.coreHealth = gameCoreMax(&game);
}

// Write the running game, or drop its save once it is over.
static void storeGame(void) {
    char path[64], temp[64];
    saved[game.sector] = 0;                              // ask the card again next time
    savePath(path, sizeof path, game.sector);
    if (game.state != STATE_PLAYING) {
        remove(path);
        if (game.state == STATE_LOST && game.invaded && bitHas(&progress.captured, game.sector)) {   // the sector is lost
            bitClear(&progress.captured, game.sector);
            bitClear(&progress.contested, game.sector);
            basePath(path, sizeof path, game.sector);
            remove(path);
            writeProgress();
        }
        if (game.state == STATE_WON && !banked) {
            basePath(path, sizeof path, game.sector);          // kept, to be defended later
            FILE *base = fopen(path, "wb");
            if (base) {
                bool written = gameSave(&game, base);
                if (fclose(base) || !written) remove(path);
            }
            bitSet(&progress.captured, game.sector);
            bitClear(&progress.contested, game.sector);
            progress.held[game.sector] = 0;
            for (int i = 1; i < ITEM_COUNT; i++) {
                reserveHere()[i] += game.inventory[i];
                // what was coming in goes on coming in while you are away
                int rate = game.rate[i] ? game.rate[i] : game.rateClock ? game.delivered[i] * 3600 / game.rateClock : 0;
                progress.produce[game.sector][i] = rate > 60000 ? 60000 : rate;
            }
            banked = true;
            writeProgress();
        }
        return;
    }
    snprintf(temp, sizeof temp, "%s/save%d.tmp", saveDir(), game.sector);
    FILE *f = fopen(temp, "wb");
    if (!f) return;
    bool ok = gameSave(&game, f);
    ok = !fclose(f) && ok;
    if (ok) { remove(path); rename(temp, path); }        // keep the old save if writing failed
    else remove(temp);
}

// What keeps the enemy base going: how many buildings and links, then both packed.
static void loadSupply(int sector) {
    char path[64];
    snprintf(path, sizeof path, "romfs:/supply%d.bin", sector);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    uint32_t head[2];
    if (fread(head, 4, 2, f) == 2 && head[0] <= MAX_FOES && head[1] < 1000000) {
        size_t flags = head[0] + (head[0] & 1), size = head[0] + 6 * (size_t)head[1];
        long from = ftell(f);
        fseek(f, 0, SEEK_END);
        long packed = ftell(f) - from;
        fseek(f, from, SEEK_SET);
        uint8_t *data = malloc(size + 2), *in = malloc(packed + 1);
        uLongf got = size;
        if (data && in && fread(in, 1, packed, f) == (size_t)packed && uncompress(data, &got, in, packed) == Z_OK && got == size) {
            memmove(data + flags, data + head[0], 6 * (size_t)head[1]);      // the links on an even address
            gameSetSupply(&game, data, head[0], (const uint16_t *)(data + flags), head[1]);
        }
        free(in);
        free(data);
    }
    fclose(f);
}

static void newGame(int sector) {
    gameInit(&game, mapW, mapH, coreX, coreY, tileData);
    gameSetSector(&game, sector);
    game.timed = true;
    game.unlocked = gameSectorBlocks(&progress, sector);
    banked = false;
    gameSetDifficulty(&game, settings.difficulty);
    game.waveTimer *= game.waveScale;
    for (int i = 0; i < spawnCount; i++) gameAddSpawn(&game, spawns[i][0], spawns[i][1]);
    if (!settings.test && !(bitHas(&progress.captured, sector))) gameTutorialStart(&game);
    char path[64];
    snprintf(path, sizeof path, "romfs:/foe%d.bin", sector);     // the enemy base
    FILE *f = fopen(path, "rb");
    u16 count = 0, foe[6];
    if (f && fread(&count, sizeof count, 1, f) != 1) count = 0;
    for (int i = 0; i < count && fread(foe, sizeof foe, 1, f) == 1; i++)
        gameAddFoe(&game, foe[0], foe[1], foe[2], foe[3], foe[4], foe[5]);
    if (f) fclose(f);
    loadSupply(sector);
    snprintf(path, sizeof path, "romfs:/make%d.bin", sector);    // and its factories
    f = fopen(path, "rb");
    u16 made[19];
    if (f && fread(&count, sizeof count, 1, f) != 1) count = 0;
    for (int i = 0; f && i < count && fread(made, sizeof made, 1, f) == 1; i++) gameAddMaker(&game, made);
    if (f) fclose(f);
    gameRefreshArea(&game);
}

// The buildings already standing when a sector is begun, as its map has them.
static void prebuild(int sector) {
    char path[64];
    snprintf(path, sizeof path, "romfs:/pre%d.bin", sector);
    FILE *f = fopen(path, "rb");
    u16 count = 0, one[4];
    if (f && fread(&count, sizeof count, 1, f) != 1) count = 0;
    static int inventory[ITEM_COUNT], stock[ITEM_COUNT], taken[ITEM_COUNT];
    memcpy(inventory, game.inventory, sizeof inventory);
    memcpy(stock, game.stock, sizeof stock);
    memcpy(taken, game.taken, sizeof taken);
    bool timed = game.timed;
    game.timed = false;                                  // they are there at once, and cost nothing
    for (int i = 0; i < count && fread(one, sizeof one, 1, f) == 1; i++) {
        for (int k = 1; k < ITEM_COUNT; k++) game.inventory[k] = 100000;
        gameSee(&game, one[1], one[2]);
        if (one[0] < TOOL_COUNT) gameBuild(&game, one[0], one[1], one[2], one[3]);
    }
    if (f) fclose(f);
    game.timed = timed;
    memcpy(game.inventory, inventory, sizeof inventory);
    memcpy(game.stock, stock, sizeof stock);
    memcpy(game.taken, taken, sizeof taken);
}

static void freshGame(int sector) {
    newGame(sector);
    prebuild(sector);
}

// Back to a captured base under attack. Its stock comes out of the reserve, where it went at capture.
static void defend(int sector) {
    char path[64];
    basePath(path, sizeof path, sector);
    FILE *f = fopen(path, "rb");
    bool loaded = f && gameLoad(&game, f);
    if (f) fclose(f);
    if (!loaded) {                                       // no base left to defend
        freshGame(sector);
        bitClear(&progress.contested, sector);
        writeProgress();
        return;
    }
    gameInvade(&game, 5 * (2 + rand() % 3));
    for (int i = 1; i < ITEM_COUNT; i++) {
        if (game.inventory[i] > reserveHere()[i]) game.inventory[i] = reserveHere()[i];
        reserveHere()[i] -= game.inventory[i];
    }
    writeProgress();
    storeGame();
}

// What the pads sent and took since last time, against the campaign's reserve.
static void campaignStock(void) {
    static bool done;
    bool changed = false;
    for (int i = 1; i < ITEM_COUNT; i++) {
        if (game.sent[i] || game.taken[i]) changed = true;
        reserveHere()[i] += game.sent[i] - game.taken[i];
        if (reserveHere()[i] < 0) reserveHere()[i] = 0;
        game.sent[i] = game.taken[i] = 0;
        game.stock[i] = reserveHere()[i];
    }
    if (game.accelerated && !done) {
        snprintf(toast, sizeof toast, "%s", L("The accelerator fires: campaign complete!", "L'accélérateur part : campagne terminée !"));
        toastTime = 10 * 60;
    }
    done = game.accelerated;
    if (changed) writeProgress();
}

// Another two minutes have been played: a captured sector may come under attack.
static void campaignTurn(void) {
    static Bits near[SECTOR_COUNT];
    Bits eligible = {0};
    char path[64];
    for (int i = 0; i < SECTOR_COUNT; i++) {
        if (!bitHas(&progress.captured, i)) continue;
        memset(&near[i], 0, sizeof near[i]);
        for (int k = 0; k < SECTOR_COUNT; k++) {
            const short *a = PLANET_SECTOR[i].v, *b = PLANET_SECTOR[k].v;
            float dot = (float)a[0] * b[0] + (float)a[1] * b[1] + (float)a[2] * b[2];
            float len = hypotf(hypotf(a[0], a[1]), a[2]) * hypotf(hypotf(b[0], b[1]), b[2]);
            if (i != k && SECTORS[i].planet == SECTORS[k].planet && dot > 0.9f * len) bitSet(&near[i], k);           // within 26 degrees
        }
        basePath(path, sizeof path, i);
        FILE *f = fopen(path, "rb");
        if (f) {
            fclose(f);
            if (i != game.sector && !hasSave(i)) bitSet(&eligible, i);
        }
    }
    progressProduce(&progress, game.sector);
    int hit = settings.invasions ? progressTurn(&progress, &eligible, near, (uint32_t)rand() * 2654435761u + 1) : -1;
    if (hit >= 0) {
        snprintf(toast, sizeof toast, L("Sector %s under attack!", "Secteur %s attaqué !"), PLANET_TEXT[settings.french][hit].name);
        toastTime = 6 * 60;
    }
    writeProgress();
}

static bool startSector(int sector) {
    char path[64];
    snprintf(path, sizeof path, "romfs:/map%d.bin", sector);
    if (!loadMap(path)) return false;
    snprintf(path, sizeof path, "romfs:/tiles%d.bin", sector);
    FILE *f = fopen(path, "rb");
    if (!f) { failed = "tiles file"; return false; }
    bool ok = unpack(f, tileData, (size_t)mapW * mapH);
    fclose(f);
    if (mini) C2D_SpriteSheetFree(mini);
    snprintf(path, sizeof path, "romfs:/gfx/minimap%d.t3x", sector);
    mini = C2D_SpriteSheetLoad(path);
    if (!ok || !mini) { failed = ok ? "minimap" : "tiles data"; return false; }
    newGame(sector);
    snprintf(path, sizeof path, "romfs:/heat%d.bin", sector);      // only maps with hot floors have one
    if ((f = fopen(path, "rb"))) {
        if (!unpack(f, game.hot, (size_t)mapW * mapH)) memset(game.hot, 0, sizeof game.hot);
        fclose(f);
    }
    savePath(path, sizeof path, sector);
    if ((f = fopen(path, "rb"))) {
        if (!gameLoad(&game, f)) freshGame(sector);         // unreadable save: start over
        fclose(f);
    } else if (bitHas(&progress.contested, sector)) defend(sector);
    else prebuild(sector);
    if (settings.test) {                                 // every block, built at once
        game.unlocked = gameSectorBlocks(&progress, sector);
        game.timed = false;
        testRefill();
    } else game.timed = true;
    return true;
}

static bool unlocked(int sector) { return settings.test || sectorUnlocked(&progress, sector) || hasSave(sector); }

// ---- main menu, laid out like the game's mobile one (without multiplayer and mods)
enum { SCREEN_MAIN, SCREEN_CAMPAIGN, SCREEN_LOAD, SCREEN_ABOUT, SCREEN_TREE, SCREEN_SETTINGS };
enum { ENTRY_CAMPAIGN, ENTRY_LOAD, ENTRY_SETTINGS, ENTRY_ABOUT, ENTRY_QUIT, ENTRY_COUNT };
static const char *ENTRIES[2][ENTRY_COUNT][2] = {
    {{"Campaign", ""}, {"Load", ""}, {"Settings", ""}, {"About", ""}, {"Quit", ""}},
    {{"Campagne", ""}, {"Charger", ""}, {"Réglages", ""}, {"À propos", ""}, {"Quitter", ""}}};

static void entryBox(int i, float *x, float *y) {       // three on the first row, two on the second
    int row = i / 3, col = i % 3;
    *x = 45 + col * 78 + row * 39;
    *y = 46 + row * 80;
}

static int entryAt(int px, int py) {
    for (int i = 0; i < ENTRY_COUNT; i++) {
        float x, y;
        entryBox(i, &x, &y);
        if (px >= x && px < x + 74 && py >= y && py < y + 74) return i;
    }
    return -1;
}

// Top screen: the logo over a slowly scrolling landscape, with a few units flying by.
static void drawBackdrop(C2D_SpriteSheet sheet, int time) {
    viewW = SCREEN_W;
    float range = mapW * TILE - SCREEN_W;
    float x = fmodf(time * 0.35f, range * 2), y = mapH * TILE / 2 + 900 * sinf(time / 1400.0f);
    drawMap(sheet, (int)(x > range ? range * 2 - x : x), (int)clampf(y, 0, mapH * TILE - SCREEN_H));
    for (int i = 0; i < 3; i++) {
        float ux = fmodf(time * (1.1f + i * 0.3f) + i * 170, SCREEN_W + 80) - 40;
        sprite(sheet, SPR_UNIT[UNIT_FLARE], ux, 120 + i * 40, (float)M_PI / 2, 0.5f, NULL);
    }
    C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32(0, 0, 0, 90));
    sprite(sheet, SPR_LOGO[0], SCREEN_W / 2, 70, 0, 0.5f, NULL);
    text(112, 214, 0.42f, WHITE, L("Unofficial 3DS port", "Portage 3DS non officiel"));
}

static void drawMainMenu(C2D_SpriteSheet sheet) {
    text(110, 16, 0.5f, ACCENT, L("Main Menu", "Menu principal"));
    for (int i = 0; i < ENTRY_COUNT; i++) {
        float x, y;
        entryBox(i, &x, &y);
        pane(x, y, 74, 74);
        static const int ICON[ENTRY_COUNT] = {0, 2, 4, 5, 6};
        sprite(sheet, SPR_MENU[ICON[i]], x + 37, y + 26, 0, 0.5f, NULL);
        u32 color = WHITE;
        for (int line = 0; line < 2; line++) {
            if (!*ENTRIES[settings.french][i][line]) continue;
            C2D_Text t;
            float w, h;
            C2D_TextFontParse(&t, font, textBuf, ENTRIES[settings.french][i][line]);
            C2D_TextGetDimensions(&t, 0.4f, 0.4f, &w, &h);
            C2D_DrawText(&t, C2D_WithColor, x + 37 - w / 2, y + 44 + line * 12, 0.5f, 0.4f, 0.4f, color);
        }
    }
}

// Laid out from the research data: one column per depth, one row per branch. It scrolls.
#define NODE_SIZE 30
#define TREE_HEIGHT 202                  // the buttons are below
static int NODE[TOOL_COUNT][2], treeRows, treeScroll, treeScrollX, treeRight;

// A block shows once the one before it has been researched.
static bool nodeShown(int i) {
    int parent = RESEARCH[i].parent;
    return parent < 0 || bitHas(&progress.researched, parent) || bitHas(&progress.researched, i);
}

static void placeNode(int tool, int depth) {
    NODE[tool][0] = 44 + depth * 38;
    if (NODE[tool][0] > treeRight) treeRight = NODE[tool][0];
    NODE[tool][1] = 4 + treeRows * 36;
    bool child = false;
    for (int i = 0; i < TOOL_COUNT; i++) {
        if (RESEARCH[i].parent != tool || !nodeShown(i)) continue;
        if (child) treeRows++;          // the first child stays on its parent's row
        child = true;
        placeNode(i, depth + 1);
    }
}

static void layoutTree(int planet) {                  // each planet has its own tree
    treeRows = treeRight = 0;
    for (int i = 0; i < TOOL_COUNT; i++) NODE[i][0] = NODE[i][1] = -1000;       // the other planet's stay out of sight
    for (int i = 0; i < TOOL_COUNT; i++)
        if (RESEARCH[i].parent < 0 && EREKIR_BLOCK[i] == planet) { placeNode(i, 0); treeRows++; }
}

static void scrollTree(int by) {
    int most = treeRows * 36 + 6 - TREE_HEIGHT;
    treeScroll += by;
    if (treeScroll > most) treeScroll = most;
    if (treeScroll < 0) treeScroll = 0;
}

static void slideTree(int by) {
    int most = treeRight + NODE_SIZE + 8 - 320;
    treeScrollX += by;
    if (treeScrollX > most) treeScrollX = most;
    if (treeScrollX < 0) treeScrollX = 0;
}

static int nodeAt(int px, int py) {
    for (int i = 0; i < TOOL_COUNT; i++)
        if (NODE[i][0] >= 0 && py < TREE_HEIGHT && px + treeScrollX >= NODE[i][0] && px + treeScrollX < NODE[i][0] + NODE_SIZE
            && py + treeScroll >= NODE[i][1] && py + treeScroll < NODE[i][1] + NODE_SIZE) return i;
    return -1;
}

// Dragging the stylus moves the tree; a touch that stays put picks a block.
static void treeTouch(u32 down, u32 held, int *node) {
    static int startX, startY, lastX, lastY;
    static bool tracking, dragging;
    touchPosition t;
    if (held & KEY_TOUCH) {
        hidTouchRead(&t);
        if (down & KEY_TOUCH) {
            tracking = t.py < TREE_HEIGHT;
            dragging = false;
            startX = lastX = t.px; startY = lastY = t.py;
        } else if (tracking) {
            if (abs(t.px - startX) > 6 || abs(t.py - startY) > 6) dragging = true;
            if (dragging) { slideTree(lastX - t.px); scrollTree(lastY - t.py); lastX = t.px; lastY = t.py; }
        }
    } else if (tracking) {
        if (!dragging && nodeAt(startX, startY) >= 0) { *node = nodeAt(startX, startY); click(SND_UI_BUTTON); }
        tracking = false;
    }
}

static void drawTree(C2D_SpriteSheet sheet, int selected, const int *inventory) {
    u32 line = C2D_Color32(120, 120, 120, 255);
    for (int i = 0; i < TOOL_COUNT; i++) {
        int p = RESEARCH[i].parent;
        if (NODE[i][0] < 0) continue;
        float x = NODE[i][0] - treeScrollX, y = NODE[i][1] + NODE_SIZE / 2 - treeScroll;
        float px = (p < 0 ? 30 : NODE[p][0] + NODE_SIZE) - treeScrollX, py = p < 0 ? 100 - treeScroll : NODE[p][1] + NODE_SIZE / 2 - treeScroll;
        C2D_DrawLine(px, py, line, x, y, line, 2, 0.3f);
    }
    if (treeScrollX < 34) {
    C2D_ViewTranslate(-treeScrollX, -treeScroll);
    pane(2, 84, 32, 32);
    C2D_Image core = atlasImage(sheet, SPR_CORE[0]);          // shrunk into its box
    float fit = 28.0f / core.subtex->width;
    C2D_DrawImageAt(core, 18 - core.subtex->width * fit / 2, 100 - core.subtex->height * fit / 2, 0.5f, NULL, fit, fit);
    C2D_ViewReset();
    }
    for (int i = 0; i < TOOL_COUNT; i++) {
        float x = NODE[i][0] - treeScrollX, y = NODE[i][1] - treeScroll;
        if (NODE[i][0] < 0 || x < -NODE_SIZE || x > 320 || y < -NODE_SIZE || y > TREE_HEIGHT) continue;
        bool done = bitHas(&progress.researched, i);
        pane(x, y, NODE_SIZE, NODE_SIZE);
        blockThumb(sheet, i, x + NODE_SIZE / 2, y + NODE_SIZE / 2, NODE_SIZE - 4);
        if (!done) C2D_DrawRectSolid(x + 2, y + 2, 0.7f, NODE_SIZE - 4, NODE_SIZE - 4,
                                     C2D_Color32(0, 0, 0, researchOpen(&progress, i) ? 110 : 200));
        if (done) frameRect(x, y, NODE_SIZE, NODE_SIZE, C2D_Color32(130, 220, 130, 255));
        if (i == selected) frameRect(x - 2, y - 2, NODE_SIZE + 4, NODE_SIZE + 4, ACCENT);
    }
    C2D_DrawRectSolid(0, TREE_HEIGHT, 0.8f, 320, 240 - TREE_HEIGHT, C2D_Color32(0, 0, 0, 255));
        bool can = !(bitHas(&progress.researched, selected)) && researchOpen(&progress, selected);
    pane(8, 206, 96, 30);
    text(30, 213, 0.45f, WHITE, L("Back", "Retour"));
    pane(112, 206, 56, 30);                                     // the block's card
    text(136, 213, 0.45f, ACCENT, "?");
    pane(176, 206, 136, 30);
    if (can) frameRect(176, 206, 136, 30, ACCENT);
    text(204, 213, 0.45f, can ? ACCENT : GRAY, L("Research", "Rechercher"));
}

static void drawTreeInfo(C2D_SpriteSheet sheet, int selected, const int *inventory, bool fromGame) {
    char line[96];
    text(20, 16, 0.6f, ACCENT, L("Tech Tree", "Arbre technologique"));
    blockThumb(sheet, selected, 36, 70, 40);
    text(64, 62, 0.55f, WHITE, BLOCK_NAMES[settings.french][selected]);
    bool done = bitHas(&progress.researched, selected);
    if (done) text(20, 100, 0.45f, C2D_Color32(130, 220, 130, 255), L("Researched", "Recherché"));
    else {
        text(20, 96, 0.4f, WHITE, L("Paid:", "Payé :"));
        drawCost(sheet, 70, 96, RESEARCH[selected].cost, progress.paid[selected], 4);
        int parent = RESEARCH[selected].parent, sector = RESEARCH[selected].sector;
        if (parent >= 0 && !(bitHas(&progress.researched, parent))) {
            snprintf(line, sizeof line, L("First: %s", "D'abord : %s"), BLOCK_NAMES[settings.french][parent]);
            text(20, 118, 0.45f, C2D_Color32(230, 80, 80, 255), line);
        } else if (sector >= 0 && !(bitHas(&progress.captured, sector))) {
            snprintf(line, sizeof line, L("First: capture %s", "D'abord : capturer %s"), PLANET_TEXT[settings.french][sector].name);
            text(20, 118, 0.45f, C2D_Color32(230, 80, 80, 255), line);
        }
    }
    text(20, 144, 0.4f, GRAY, fromGame ? L("In the core:", "Dans le noyau :") : L("In reserve:", "En réserve :"));
    int shown = 0;
    for (int i = 1; i < ITEM_COUNT; i++) {
        if (i != ITEM_COPPER && !inventory[i]) continue;
        float x = 24 + (shown % 4) * 70, y = 162 + (shown / 4) * 13;
        sprite(sheet, SPR_ITEM[i - 1], x, y, 0, 0.7f, NULL);
        snprintf(line, sizeof line, "%d", inventory[i]);
        text(x + 8, y - 7, 0.4f, WHITE, line);
        shown++;
    }
    if (!fromGame) text(20, 214, 0.4f, GRAY, L("The reserve fills when you capture sectors.", "La réserve se remplit en capturant des secteurs."));
}

static void backButton(void);

// Every running game and kept base, the captured sectors, the research and the reserve.
static void eraseSave(void) {
    char path[64];
    for (int i = 0; i < SECTOR_COUNT; i++) {
        savePath(path, sizeof path, i);
        remove(path);
        basePath(path, sizeof path, i);
        remove(path);
        snprintf(path, sizeof path, "%s/save%d.tmp", saveDir(), i);
        remove(path);
    }
    snprintf(path, sizeof path, "%s/progress.bin", saveDir());
    remove(path);
    savesChanged();
    memset(&progress, 0, sizeof progress);
    gameStartResearch(&progress);
    testProgress();
}

// Into or out of the test mode: the other set of games and progress.
static void switchMode(void) {
    mkdir(SAVE_DIR "/test", 0777);
    savesChanged();
    readProgress();
}

#include "options.inc"

static void backButton(void) {
    pane(110, 206, 100, 30);
    text(140, 213, 0.45f, WHITE, L("Back", "Retour"));
}

#define ROWS 5
static int listTop;                      // first sector shown, in menu order

static void scrollList(int by) {
    listTop += by;
    if (listTop > SECTOR_COUNT - ROWS) listTop = SECTOR_COUNT - ROWS;
    if (listTop < 0) listTop = 0;
}

static void drawSectorList(bool loading);
#include "planet.inc"

static void drawSectorList(bool loading) {
    (void)loading;
    text(92, 2, 0.45f, ACCENT, L("Load Game", "Charger une partie"));
    char count[48];
    snprintf(count, sizeof count, "%d-%d/%d", listTop + 1, listTop + ROWS, SECTOR_COUNT);
    text(262, 3, 0.36f, GRAY, count);
    for (int row = 0; row < ROWS; row++) {
        int i = SECTOR_ORDER[listTop + row];
        float y = 16 + row * 37;
        bool usable = hasSave(i);
        pane(20, y, 280, 34);
        if (usable) frameRect(20, y, 280, 34, ACCENT);
        text(34, y + 3, 0.45f, usable ? WHITE : GRAY, PLANET_TEXT[settings.french][i].name);
        char status[96];
        sectorStatus(i, status, sizeof status);
        text(34, y + 19, 0.36f, GRAY, usable ? status : L("No save", "Aucune sauvegarde"));
    }
    backButton();
}

// Textures and sounds live in linear memory, and the libraries' even split leaves it too little for the
// minimap of a large map. The ordinary heap only holds the map and small things: give the rest to linear.
u32 __ctru_heap_size = 10u << 20;

int main(void) {
    romfsInit();
    loadIcons();
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(12288);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

    C2D_SpriteSheet sheet = C2D_SpriteSheetLoad("romfs:/gfx/atlas.t3x");
    sheet2 = C2D_SpriteSheetLoad("romfs:/gfx/atlas2.t3x");
    mkdir("sdmc:/3ds", 0777);
    mkdir(SAVE_DIR, 0777);
    loadEdges();
    readSettings();
    switchMode();
    audioReady = audioInit();
    if (audioReady) sfxInit();
    srand((unsigned)osGetTime());
    bool ok = sheet != NULL && sheet2 != NULL;
    textBuf = C2D_TextBufNew(4096);
    font = C2D_FontLoad("romfs:/font.bcfnt");
    ok = ok && font;

    if (ok) {
        C2D_Image first = atlasImage(sheet, 0);
        C3D_TexSetFilter(first.tex, GPU_NEAREST, GPU_NEAREST);
    }

    float camX = 0, camY = 0;
    float scale = 1;                                 // minimap pixels per tile
    int curX = 0, curY = 0, tool = TOOL_CONVEYOR, dir = DIR_EAST, frame = 0;
    bool paused = false;
    bool buildMode = false, erasing = false, drawing = false, palette = false;
    bool commanding = false, boxing = false;          // command mode, and the box being dragged
    int boxX = 0, boxY = 0, boxToX = 0, boxToY = 0;
    float eyeX = 0, eyeY = 0;                         // where command mode looks
    int startX = 0, startY = 0;          // where the stylus line began
    int tab = 2;
    bool inMenu = true, treeInGame = false;
    bool card = false, treeCard = false;             // a block's card on the top screen
    int cardTool = 0;                                // the block it is about
    int window = -1;                                 // the sorter or store looked into, while building
    int node = TOOL_CONVEYOR;
    int ticks = 0, screen = SCREEN_MAIN, menuTime = 0;
    ok = ok && loadMap("romfs:/map0.bin");

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        sfxFrame();
        if (inMenu && (down & (KEY_TOUCH | KEY_B))) click(SND_UI_BUTTON);
        if (screen != SCREEN_TREE && !treeInGame) treeCard = false;
        if ((screen == SCREEN_TREE || treeInGame) && (down & KEY_X)) treeCard = !treeCard;
        musicFrame(!inMenu ? MUSIC_GAME : screen == SCREEN_CAMPAIGN || screen == SCREEN_TREE ? MUSIC_PLANET : MUSIC_MENU);
        if (ok && inMenu) {
            int choice = -1;                 // sector to start
            circlePosition scroll;
            hidCircleRead(&scroll);
            if (screen == SCREEN_LOAD) {
                static int held_for;                 // one step, then repeat while held
                int way = (held & KEY_DDOWN) || scroll.dy < -60 ? 1 : (held & KEY_DUP) || scroll.dy > 60 ? -1 : 0;
                if (!way) held_for = 0;
                else if (held_for++ % 10 == 0) scrollList(way);
            }
            if (screen == SCREEN_TREE) {
                treeTouch(down, held, &node);
                if (abs(scroll.dx) > 25) slideTree(scroll.dx / 30);
                if (abs(scroll.dy) > 25) scrollTree(-scroll.dy / 30);
                if (held & KEY_DUP) scrollTree(-4);
                if (held & KEY_DDOWN) scrollTree(4);
            }
            if ((down & (KEY_B | KEY_START)) && screen != SCREEN_MAIN)
                screen = screen == SCREEN_TREE ? SCREEN_CAMPAIGN : SCREEN_MAIN;
            else if (down & KEY_START) break;
            if (screen == SCREEN_CAMPAIGN) {
                int action = planetInput(down, held);
                if (action == PLANET_BACK) screen = SCREEN_MAIN;
                else if (action == PLANET_TREE) {
                    screen = SCREEN_TREE;
                    treeScroll = treeScrollX = 0;
                    layoutTree(SECTORS[picked].planet);
                    node = SECTORS[picked].planet ? TOOL_DUCT : TOOL_CONVEYOR;
                }
                else if (action == PLANET_PLAY) choice = picked;
            } else
            if (down & KEY_TOUCH) {
                touchPosition t;
                hidTouchRead(&t);
                if (screen == SCREEN_MAIN) {
                    int entry = entryAt(t.px, t.py);
                    if (entry == ENTRY_CAMPAIGN) { screen = SCREEN_CAMPAIGN; openPlanet(); }
                    if (entry == ENTRY_LOAD) screen = SCREEN_LOAD;
                    if (entry == ENTRY_ABOUT) screen = SCREEN_ABOUT;
                    if (entry == ENTRY_SETTINGS) { screen = SCREEN_SETTINGS; wipeArmed = wiped = false; }
                    if (entry == ENTRY_QUIT) break;
                } else if (screen == SCREEN_TREE) {
                    if (t.py >= 206 && t.px >= 8 && t.px < 104) screen = SCREEN_CAMPAIGN;
                    if (t.py >= 206 && t.px >= 112 && t.px < 168) treeCard = !treeCard;
                    if (t.py >= 206 && t.px >= 176 && researchSpend(&progress, node, reserveFor(node))) {
                        layoutTree(EREKIR_BLOCK[node]);      // what it opens comes into view
                        click(SND_UI_UNLOCK);
                        writeProgress();
                    }
                } else if (t.py >= 206 && t.px >= 110 && t.px < 210) screen = SCREEN_MAIN;
                else if (screen == SCREEN_SETTINGS) tapSettings(t.px, t.py);
                else if (screen != SCREEN_ABOUT) {
                    int row = (t.py - 16) / 37, i = row >= 0 && row < ROWS ? SECTOR_ORDER[listTop + row] : -1;
                    if (t.px >= 20 && t.px < 300 && t.py >= 16 && i >= 0 && (t.py - 16) % 37 < 34 && hasSave(i))
                        choice = i;
                }
            }
            if (choice >= 0) {
                ok = startSector(choice);
                inMenu = false;
                buildMode = erasing = drawing = palette = paused = commanding = boxing = false;
                viewW = SCREEN_W;
                tool = ok ? planetBar() : TOOL_CONVEYOR; dir = DIR_EAST; ticks = 0;
                if (ok) { scale = (float)MAP_SIZE / (mapW > mapH ? mapW : mapH); curX = (int)game.drone.x; curY = (int)game.drone.y; }
            }
            if (inMenu) {
                C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
                C2D_TextBufClear(textBuf);
                C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
                C2D_SceneBegin(top);
                C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
                if (screen == SCREEN_TREE && treeCard) drawInfo(sheet, node, reserveFor(node));
                else if (screen == SCREEN_TREE) drawTreeInfo(sheet, node, reserveFor(node), false);
                else if (screen == SCREEN_CAMPAIGN) drawSectorInfo();
                else if (screen == SCREEN_SETTINGS) drawSettingsHelp();
                else drawBackdrop(sheet, menuTime++);
                drawNotes();
                C2D_TargetClear(bottom, C2D_Color32(0, 0, 0, 255));
                C2D_SceneBegin(bottom);
                C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
                if (screen == SCREEN_TREE) drawTree(sheet, node, reserveFor(node));
                else if (screen == SCREEN_CAMPAIGN) drawPlanet();
                else if (screen == SCREEN_MAIN) drawMainMenu(sheet);
                else if (screen == SCREEN_SETTINGS) drawSettings();
                else if (screen == SCREEN_ABOUT) {
                    text(16, 30, 0.45f, ACCENT, L("Mindustry, by Anuken", "Mindustry, par Anuken"));
                    text(16, 60, 0.42f, WHITE, L("Unofficial port for the 3DS.\nThe game's code, maps, images, music and font,\nunder the GPL-3.0 licence.", "Portage non officiel pour 3DS.\nCode, cartes, images, musique et police du jeu,\nsous licence GPL-3.0."));
                    text(16, 130, 0.42f, GRAY, "github.com/Anuken/Mindustry");
                    backButton();
                } else drawSectorList(screen == SCREEN_LOAD);
                C3D_FrameEnd(0);
            }
            continue;
        }
        // scroll the tech tree with the stick or the D-pad
        if (ok && treeInGame) {
            circlePosition pad;
            hidCircleRead(&pad);
            treeTouch(down, held, &node);
            if (abs(pad.dx) > 25) slideTree(pad.dx / 30);
            if (abs(pad.dy) > 25) scrollTree(-pad.dy / 30);
            if (held & KEY_DUP) scrollTree(-4);
            if (held & KEY_DDOWN) scrollTree(4);
        }
        if (ok && treeInGame) {             // the game waits while the tree is open
            if (down & (KEY_B | KEY_START)) treeInGame = false;
            if (down & KEY_TOUCH) {
                touchPosition t;
                hidTouchRead(&t);
                click(SND_UI_BUTTON);
                if (t.py >= 206 && t.px >= 8 && t.px < 104) treeInGame = false;
                if (t.py >= 206 && t.px >= 112 && t.px < 168) treeCard = !treeCard;
                if (t.py >= 206 && t.px >= 176 && researchSpend(&progress, node, game.inventory)) {
                    layoutTree(EREKIR_BLOCK[node]);      // what it opens comes into view
                    game.unlocked = gameSectorBlocks(&progress, game.sector);
                    click(SND_UI_UNLOCK);
                    writeProgress();
                    storeGame();             // keep the spent copper spent
                }
            }
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
            C2D_TextBufClear(textBuf);
            C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
            C2D_SceneBegin(top);
            C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
            if (treeCard) drawInfo(sheet, node, game.inventory);
            else drawTreeInfo(sheet, node, game.inventory, true);
            C2D_TargetClear(bottom, C2D_Color32(0, 0, 0, 255));
            C2D_SceneBegin(bottom);
            C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
            drawTree(sheet, node, game.inventory);
            C3D_FrameEnd(0);
            continue;
        }
        if (down & KEY_START) {             // back to the sector screen, game saved
            logicView = LU_OFF;
            if (!ok) break;
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);           // say why it stops for a moment
            C2D_TextBufClear(textBuf);
            C2D_SceneBegin(top);
            C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
            pane(130, 102, 140, 36);
            text(160, 112, 0.5f, ACCENT, L("Saving...", "Sauvegarde..."));
            C3D_FrameEnd(0);
            storeGame();
            inMenu = true;
            card = false;
            screen = SCREEN_MAIN;
            ok = loadMap("romfs:/map0.bin");       // the menu's landscape
            continue;
        }

        bool inLogic = ok && buildMode && logicView;
        if (inLogic) {                                  // it has the stylus and the buttons
            touchPosition t = {0};
            bool touched = down & KEY_TOUCH;
            if (touched) hidTouchRead(&t);
            logicInput(down, touched, t.px, t.py, (int)camX, (int)camY);
            down &= KEY_TOUCH | KEY_START;
            drawing = false;
        }
        if (ok) {
            bool look = false, toggle = (down & KEY_R) && !commanding;
            float lookX = 0, lookY = 0;
            if (buildMode && (down & KEY_L)) { for (int k = 0; k < TOOL_COUNT; k++) { tool = (tool + 1) % TOOL_COUNT; if (bitHas(&game.unlocked, tool)) break; }
                erasing = false; remember(tool); }
            if (buildMode && (down & KEY_Y)) dir = (dir + 1) % 4;
            if (card && (down & KEY_B)) card = false;
            else if (!buildMode && (down & KEY_B) && (commanding || game.allyCount)) {
                commanding = !commanding;
                boxing = card = false;
                eyeX = game.drone.x; eyeY = game.drone.y;
                viewW = commanding ? 320 : SCREEN_W;
            }
            int dirBefore = dir;
            static int skipping;             // holding X ends the tutorial
            skipping = !buildMode && (held & KEY_X) && (game.tutorial || !game.hideGoals) ? skipping + 1 : 0;
            if (skipping > 60) { if (game.tutorial) game.tutorial = 0; else game.hideGoals = true; skipping = 0; }
            if (down & KEY_SELECT) {
                if (game.state == STATE_PLAYING) { if (!paused && !gameTutorialCalm(&game)) gameCallWave(&game); }
                else {
                    freshGame(game.sector);
                    curX = (int)game.drone.x; curY = (int)game.drone.y;
                }
            }
            if (down & KEY_TOUCH) {                         // buttons click, the map does not
                touchPosition t;
                hidTouchRead(&t);
                if (!(buildMode || commanding) || t.py >= BAR_Y) click(SND_UI_BUTTON);
            }
            if (drawing && !(held & KEY_TOUCH)) {          // stylus lifted: build the line
                if (buildMode) gameLine(&game, tool, erasing, &dir, startX, startY, curX, curY);
                drawing = false;
            }
            if (!buildMode) schem = SCHEM_OFF, logicView = LU_OFF;
            if (schem && !(held & KEY_TOUCH)) schemLift();
            if (buildMode && schem && (down & KEY_Y)) gameTurnSchematic(&held_schem);
            if (buildMode && schem && (held & KEY_TOUCH)) {
                touchPosition t;
                hidTouchRead(&t);
                schemTouch(t.px, t.py, down & KEY_TOUCH, (int)camX, (int)camY);
            } else if (buildMode && !schem && !inLogic && (held & KEY_TOUCH)) {
                touchPosition t;
                hidTouchRead(&t);
                bool fresh = down & KEY_TOUCH;
                if (fresh && t.py >= BAR_Y) {
                    int slot = t.px / SLOT;
                    if (slot == 0) { palette = !palette; tab = categoryOf(tool); }
                    else {
                        palette = false;
                        if (slot <= RECENT) {
                            if (bitHas(&game.unlocked, recent[slot - 1])) { tool = recent[slot - 1]; erasing = false; }
                        }
                        else if (slot == 6) erasing = !erasing;
                        else toggle = true;
                    }
                } else if (fresh && palette) touchPalette(t.px, t.py, &tool, &tab, &erasing, &palette);
                else if (fresh && window >= 0) window = touchPicker(t.px, t.py, window);
                else if (fresh && t.py < 34 && t.px < 40) paused = !paused;
                else if (fresh && t.py < 34 && t.px >= 280) dir = (dir + 1) % 4;
                else if (fresh && t.py < 34 && t.px >= 232) { schemOpen(); drawing = false; }
                else if (drawing && t.py >= BAR_Y) drawing = false;       // slide onto the bar to cancel
                else if ((fresh || drawing) && t.py < BAR_Y) {
                    float wx = t.px + (int)camX, wy = t.py + (int)camY;
                    // large blocks are centred under the stylus
                    int size = erasing ? 1 : gameSize(tool), shift = (size - 1) * 8;
                    int tx = (int)((wx - shift) / TILE), ty = (int)((wy + shift) / TILE);
                    tx = tx < 0 ? 0 : tx > mapW - 3 ? mapW - 3 : tx;
                    ty = ty < 2 ? 2 : ty > mapH - 1 ? mapH - 1 : ty;
                    int px = (int)(wx / TILE), py = (int)(wy / TILE);       // the tile under the stylus
                    int under = px >= 0 && py >= 0 && px < game.w && py < game.h ? game.kind[py * game.w + px] : CELL_EMPTY;
                    if (fresh && !erasing && isLogicBlock(under)) {                 // open it
                        int at = game.index[py * game.w + px];
                        logicOpen(game.defenses[at].y * game.w + game.defenses[at].x);
                        window = -1;
                    } else if (fresh && !erasing && (under == CELL_DOOR || under == CELL_BIGDOOR || under == CELL_BLASTDOOR || under == CELL_SWITCH)) {
                        gameConfigure(&game, px, py, !game.defenses[game.index[py * game.w + px]].item);
                    } else if (fresh && !erasing && isWindow(px, py)) {             // look into it
                        window = game.index[py * game.w + px];
                        window = game.defenses[window].y * game.w + game.defenses[window].x;
                    } else if (fresh) { startX = tx; startY = ty; drawing = true; }
                    else if (drawing) gameLineEnd(startX, startY, &tx, &ty);
                    curX = tx; curY = ty;
                }
            } else if (commanding && (held & KEY_TOUCH)) {
                touchPosition t;
                hidTouchRead(&t);
                if (down & KEY_TOUCH) {
                    if (t.py >= BAR_Y) {
                        int k = t.px < 56 ? -1 : (t.px - 56) / 44;
                        if (k == 0) gameSelect(&game, 0, 0, game.w, game.h);
                        if (k == 1) gameOrderClear(&game);
                        if (k == 2) gamePickUp(&game);
                        if (k == 3) gameSetDown(&game);
                        if (k == 4) gameBoost(&game);
                        if (k >= 5) { commanding = false; viewW = SCREEN_W; }
                    } else if (t.px < 38 && t.py < 34) paused = !paused;
                    else { boxing = true; boxX = boxToX = t.px; boxY = boxToY = t.py; }
                } else if (boxing) { boxToX = t.px; boxToY = t.py < BAR_Y ? t.py : BAR_Y - 1; }
            } else if (!buildMode && !commanding && (held & KEY_TOUCH)) {
                touchPosition t;
                hidTouchRead(&t);
                if ((down & KEY_TOUCH) && t.px >= PANEL_X + 2 && t.px < PANEL_X + 70 && t.py >= 192)
                    toggle = true;
                else if ((down & KEY_TOUCH) && t.px >= PANEL_X + 72 && t.px < CAT_X && t.py >= 192) {
                    treeInGame = true;
                    treeScroll = treeScrollX = 0;
                    layoutTree(SECTORS[game.sector].planet);
                    node = SECTORS[game.sector].planet ? TOOL_DUCT : TOOL_CONVEYOR;
                }
                else if ((down & KEY_TOUCH) && t.px >= PANEL_X && t.py < 44) {
                    int shown = hovered(NULL);
                    if (card) card = false;
                    else if (shown >= 0) { cardTool = shown; card = true; }
                } else {
                    bool button = (down & KEY_TOUCH) && touchMenu(t.px, t.py, &paused);
                    // hold the minimap to look somewhere else
                    if (!button && t.px >= MAP_X && t.px < MAP_X + MAP_SIZE && t.py >= MAP_Y) {
                        look = true;
                        lookX = (t.px - mapLeft(scale)) / scale;
                        lookY = (t.py - mapTop(scale)) / scale;
                    }
                }
            }
            if ((down & (KEY_Y | KEY_TOUCH)) && dir != dirBefore) click(SND_BLOCK_ROTATE);
            if (boxing && !(held & KEY_TOUCH)) {             // stylus lifted: a box selects, a tap orders
                boxing = false;
                float x0 = (camX + (boxX < boxToX ? boxX : boxToX)) / TILE, x1 = (camX + (boxX > boxToX ? boxX : boxToX)) / TILE;
                float y0 = (camY + (boxY < boxToY ? boxY : boxToY)) / TILE, y1 = (camY + (boxY > boxToY ? boxY : boxToY)) / TILE;
                if (abs(boxToX - boxX) > 8 || abs(boxToY - boxY) > 8) gameSelect(&game, x0, y0, x1, y1);
                else {
                    int near = -1;                           // a tap on one of yours picks it
                    float reach = 0.8f;
                    for (int i = 0; i < game.allyCount; i++) {
                        float d = hypotf(game.allies[i].x - x0, game.allies[i].y - y0);
                        if (d < reach) { reach = d; near = i; }
                    }
                    if (near >= 0) game.chosen[near] = !game.chosen[near];
                    else if (gameSelected(&game)) gameOrder(&game, x0, y0);
                }
            }
            if (toggle) {
                card = false;
                window = -1;
                buildMode = !buildMode;
                erasing = drawing = palette = false;
                curX = (int)game.drone.x; curY = (int)game.drone.y;
                viewW = buildMode ? 320 : SCREEN_W;
            }

            circlePosition pad;
            hidCircleRead(&pad);
            game.inputX = abs(pad.dx) > 25 ? clampf(pad.dx / 140.0f, -1, 1) : 0;
            game.inputY = abs(pad.dy) > 25 ? clampf(-pad.dy / 140.0f, -1, 1) : 0;
            if (commanding) {                                // the stick moves the view, not the drone
                eyeX = clampf(eyeX + game.inputX * 0.4f, game.areaX0, game.areaX1);
                eyeY = clampf(eyeY + game.inputY * 0.4f, game.areaY0, game.areaY1);
                game.inputX = game.inputY = 0;
            }

            game.mineOff = buildMode || commanding || !(held & KEY_A);
            if (!paused && !card && !(buildMode && logicPauses())) {
                int before = game.state;
                campaignStock();
                gameTick(&game);
                testRefill();
                frame++;
                if (game.state == STATE_PLAYING && ++progress.clock >= TURN_TICKS) {
                    progress.clock = 0;
                    campaignTurn();
                }
                // save when the sector ends, and once a minute
                if (game.state != before || ++ticks >= 3600) { storeGame(); ticks = 0; }
            }

            float fx = commanding ? eyeX : look ? lookX : game.drone.x, fy = commanding ? eyeY : look ? lookY : game.drone.y;
            int viewH = buildMode || commanding ? BAR_Y : SCREEN_H;
            camX = clampf(fx * TILE - viewW / 2, game.areaX0 * TILE, game.areaX1 * TILE - viewW);
            camY = clampf(fy * TILE - viewH / 2, game.areaY0 * TILE, game.areaY1 * TILE - SCREEN_H);
            playHeard(&game, (camX + viewW / 2) / TILE, (camY + viewH / 2) / TILE);
        }

        playLoops((camX + viewW / 2) / TILE, (camY + SCREEN_H / 2) / TILE, ok && !inMenu && !paused && !card, frame);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(textBuf);
        bool low = buildMode || commanding;              // the map is on the touch screen
        C3D_RenderTarget *mapScreen = low ? bottom : top, *menuScreen = low ? top : bottom;
        C2D_TargetClear(mapScreen, ok ? C2D_Color32(0, 0, 0, 255) : C2D_Color32(160, 0, 0, 255));
        C2D_SceneBegin(mapScreen);
        // draw in order, without the depth test: transparent pixels must not hide what comes next
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
        if (!ok) {                                       // the red screen says what went wrong
            char line[96];
            snprintf(line, sizeof line, "Loading failed: %s", failed);
            text(20, 90, 0.55f, C2D_Color32(255, 255, 255, 255), line);
            snprintf(line, sizeof line, "heap %lu KB, linear free %lu KB", (unsigned long)(envGetHeapSize() / 1024),
                     (unsigned long)(linearSpaceFree() / 1024));
            text(20, 120, 0.45f, C2D_Color32(255, 255, 255, 255), line);
            text(20, 160, 0.45f, C2D_Color32(255, 255, 255, 255), "START: quit");
        }
        if (ok && card) drawInfo(sheet, cardTool, game.inventory);
        else if (ok) {
            drawMap(sheet, (int)camX, (int)camY);
            drawBuildings(sheet, (int)camX, (int)camY, frame);
            drawCombat(sheet, (int)camX, (int)camY);
            drawMissiles((int)camX, (int)camY);
            drawPending((int)camX, (int)camY);
            drawFog((int)camX, (int)camY);
            drawWeather((int)camX, (int)camY, frame);
            if (buildMode && logicView == LU_LINKS) drawLinks((int)camX, (int)camY);
            else if (buildMode && logicView) drawLogic();
            else if (buildMode && schem) schemDraw(sheet, (int)camX, (int)camY);
            else if (buildMode) {
                if (drawing) drawLine(sheet, tool, erasing, startX, startY, curX, curY, dir, (int)camX, (int)camY);
                else drawCursor(sheet, tool, curX, curY, dir, (int)camX, (int)camY);
                drawToolbar(sheet, tool, erasing, dir, paused, palette, tab);
                if (window >= 0 && !isWindow(window % game.w, window / game.w)) window = -1;     // it is gone
                if (window >= 0) drawPicker(sheet, window);
            }
            if (commanding) {
                if (boxing) {
                    float x = boxX < boxToX ? boxX : boxToX, y = boxY < boxToY ? boxY : boxToY;
                    float w = abs(boxToX - boxX), h = abs(boxToY - boxY);
                    C2D_DrawRectSolid(x, y, 0.9f, w, h, C2D_Color32(120, 220, 120, 50));
                    frameRect(x, y, w, h, C2D_Color32(120, 220, 120, 220));
                }
                drawCommandBar(sheet, paused);
            }
            if (!low) { drawObjective(false); drawGuardian(); drawState(paused); }
        }
        C2D_TargetClear(menuScreen, C2D_Color32(0, 0, 0, 255));
        C2D_SceneBegin(menuScreen);
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
        if (ok) {
            if (low) C2D_ViewTranslate(40, 0);             // same panel, centred on the wider screen
            drawMenu(sheet, paused, buildMode && !erasing ? tool : -1);
            drawMinimap(mini, scale, camX, camY, low ? BAR_Y : SCREEN_H);
            C2D_Flush();
            C2D_ViewReset();
            if (low) { drawObjective(true); drawState(paused); }         // the menu screen is the top one here
        }
        if (ok && !card) {                               // notes go on the top screen, whatever it shows
            C2D_SceneBegin(top);
            drawNotes();
        }
        C3D_FrameEnd(0);
    }

    if (ok && !inMenu) storeGame();         // closing from the HOME menu keeps the game
    free(layers[0]);                                     // one block with the ranks
    free(edges);
    C2D_TextBufDelete(textBuf);
    if (font) C2D_FontFree(font);
    if (sheet) C2D_SpriteSheetFree(sheet);
    if (sheet2) C2D_SpriteSheetFree(sheet2);
    if (mini) C2D_SpriteSheetFree(mini);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    sfxExit();
    audioExit();
    romfsExit();
    return 0;
}
