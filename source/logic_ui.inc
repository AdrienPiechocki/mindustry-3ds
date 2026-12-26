// The logic blocks on the touch screen: the program of a processor and its editor, its links, its
// variables, what a message says, a memory cell holds and a display shows. Opened by a tap on the block,
// while building. GPL-3.0.

enum { LU_OFF, LU_CODE, LU_ADD, LU_VARS, LU_LINKS, LU_MESSAGE, LU_MEMORY, LU_SCREEN };
#define CODE_ROWS 11
#define CODE_WIDE 200                        // bytes of a line in the editor
static int logicView, logicCell, codeAt, codeTop, listTop, codeLines;
static char codeLine[LOGIC_LINES][CODE_WIDE];

static bool askText(const char *hint, char *value, size_t size, bool many) {
    SwkbdState keyboard;
    swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, size - 1);
    swkbdSetHintText(&keyboard, hint);
    swkbdSetInitialText(&keyboard, value);
    if (many) swkbdSetFeatures(&keyboard, SWKBD_MULTILINE);
    static char typed[1024];
    if (swkbdInputText(&keyboard, typed, sizeof typed) != SWKBD_BUTTON_RIGHT) return false;
    snprintf(value, size, "%.*s", (int)size - 1, typed);
    return true;
}

static void splitCode(const char *code) {
    codeLines = 0;
    while (*code && codeLines < LOGIC_LINES) {
        const char *end = strchr(code, '\n');
        int len = end ? end - code : (int)strlen(code);
        snprintf(codeLine[codeLines++], CODE_WIDE, "%.*s", len, code);
        code += len + (end != NULL);
    }
}
static void joinCode(Proc *p) {
    static char all[LOGIC_TEXT];
    int n = 0;
    all[0] = 0;
    for (int i = 0; i < codeLines; i++) {
        int len = strlen(codeLine[i]);
        if (n + len + 2 > LOGIC_TEXT) break;
        memcpy(all + n, codeLine[i], len);
        n += len;
        all[n++] = '\n';
        all[n] = 0;
    }
    gameProcCode(p, all);
}

// Jumps name the instruction they go to: keep them on it when one is put in or taken out before it.
static bool isStatement(const char *line) {
    while (*line == ' ') line++;
    int len = strlen(line);
    return len && *line != '#' && !(line[len - 1] == ':' && !strchr(line, ' '));
}
static void moveJumps(int line, int by) {
    int at = 0;
    for (int i = 0; i < line; i++) at += isStatement(codeLine[i]);
    for (int i = 0; i < codeLines; i++) {
        char *end;
        if (strncmp(codeLine[i], "jump ", 5)) continue;
        long to = strtol(codeLine[i] + 5, &end, 10);
        if (end == codeLine[i] + 5 || (*end && *end != ' ') || to < (by > 0 ? at : at + 1)) continue;
        char rest[CODE_WIDE];
        snprintf(rest, sizeof rest, "%s", end);
        snprintf(codeLine[i], CODE_WIDE, "jump %ld%.180s", to + by, rest);
    }
}

// The instructions, as the game's editor adds them.
static const char *const TEMPLATES[] = {
    "read result cell1 0", "write result cell1 0", "draw clear 0 0 0 0 0 0", "print \"frog\"", "printchar 65", "format \"frog\"",
    "drawflush display1", "printflush message1", "getlink result 0", "control enabled block1 0 0 0 0",
    "radar enemy any any distance turret1 1 result", "sensor result block1 @copper", "set result 0", "op add result a b",
    "select result notEqual x false a b", "wait 0.5", "stop", "lookup item result 0", "packcolor result 1 0 0 1",
    "unpackcolor r g b a color", "end", "jump -1 notEqual x false", "ubind @poly", "ucontrol move 0 0 0 0 0",
    "uradar enemy any any distance 0 1 result", "ulocate building core true @copper outx outy found building"};
#define TEMPLATE_COUNT ((int)(sizeof TEMPLATES / sizeof *TEMPLATES))

static void logicOpen(int cell) {
    int kind = game.kind[cell];
    logicCell = cell;
    codeAt = codeTop = listTop = 0;
    if (kind == CELL_MESSAGE || kind == CELL_RMESSAGE) logicView = LU_MESSAGE;
    else if (kind == CELL_MEMCELL || kind == CELL_MEMBANK) logicView = LU_MEMORY;
    else if (kind == CELL_DISPLAY || kind == CELL_BIGDISPLAY) logicView = LU_SCREEN;
    else {
        Proc *p = gameProc(&game, cell);
        if (!p) return;
        splitCode(p->code);
        logicView = LU_CODE;
    }
}
static bool isLogicBlock(int kind) { return kind >= CELL_MESSAGE && kind <= CELL_RMESSAGE && kind != CELL_SWITCH; }
static bool logicPauses(void) { return logicView && logicView != LU_LINKS && logicView != LU_SCREEN; }

static void programPath(char *path, size_t size, const char *name) {
    char dir[80];
    snprintf(dir, sizeof dir, "%s/logic", saveDir());
    mkdir(dir, 0777);
    snprintf(path, size, "%s/%s.mlog", dir, name);
}
static void programFile(Proc *p, bool load) {
    static char name[40] = "program";
    if (!askText(load ? L("Program to load", "Programme à charger") : L("Save the program as", "Enregistrer sous"), name, sizeof name, false) || !name[0]) return;
    for (char *c = name; *c; c++) if (*c == '/' || *c == '\\') *c = '_';
    char path[140];
    programPath(path, sizeof path, name);
    FILE *f = fopen(path, load ? "rb" : "wb");
    if (!f) return;
    if (load) {
        static char code[LOGIC_TEXT];
        size_t got = fread(code, 1, sizeof code - 1, f);
        code[got] = 0;
        int n = 0;
        for (size_t i = 0; i < got; i++) if (code[i] != '\r') code[n++] = code[i];
        code[n] = 0;
        gameProcCode(p, code);
        splitCode(p->code);
        codeAt = codeTop = 0;
    } else fwrite(p->code, 1, strlen(p->code), f);
    fclose(f);
}

static void keepVisible(void) {
    if (codeAt >= codeLines) codeAt = codeLines - 1;
    if (codeAt < 0) codeAt = 0;
    if (codeAt < codeTop) codeTop = codeAt;
    if (codeAt >= codeTop + CODE_ROWS) codeTop = codeAt - CODE_ROWS + 1;
}

static void editLine(Proc *p) {
    if (!codeLines) return;
    char value[CODE_WIDE];
    snprintf(value, sizeof value, "%s", codeLine[codeAt]);
    if (!askText("mlog", value, sizeof value, false)) return;
    snprintf(codeLine[codeAt], CODE_WIDE, "%s", value);
    joinCode(p);
}

static void codeButton(Proc *p, int button) {
    if (button == 0) editLine(p);
    else if (button == 1) { if (codeLines < LOGIC_LINES) logicView = LU_ADD; }
    else if (button == 2 && codeLines) {
        if (isStatement(codeLine[codeAt])) moveJumps(codeAt, -1);
        memmove(codeLine[codeAt], codeLine[codeAt + 1], (codeLines - codeAt - 1) * CODE_WIDE);
        codeLines--;
        joinCode(p);
    } else if (button == 3 || button == 4) {
        int to = codeAt + (button == 3 ? -1 : 1);
        if (to >= 0 && to < codeLines) {
            char kept[CODE_WIDE];
            memcpy(kept, codeLine[codeAt], CODE_WIDE);
            memcpy(codeLine[codeAt], codeLine[to], CODE_WIDE);
            memcpy(codeLine[to], kept, CODE_WIDE);
            codeAt = to;
            joinCode(p);
        }
    } else if (button == 5) { logicView = LU_LINKS; return; }
    else if (button == 6) { logicView = LU_VARS; listTop = 0; }
    else if (button == 7) programFile(p, true);
    else if (button == 8) programFile(p, false);
    else if (button == 9) logicView = LU_OFF;
    keepVisible();
}

// The stylus and buttons while a logic block is open. In the links view the map shows through.
static void logicInput(u32 down, bool touched, int px, int py, int camX, int camY) {
    if (game.kind[logicCell] == CELL_EMPTY) { logicView = LU_OFF; return; }
    Proc *p = logicView == LU_CODE || logicView == LU_ADD || logicView == LU_VARS || logicView == LU_LINKS ? gameProc(&game, logicCell) : NULL;
    if (down & KEY_B) {
        logicView = logicView == LU_ADD || logicView == LU_VARS || logicView == LU_LINKS ? LU_CODE : LU_OFF;
        return;
    }
    if (logicView == LU_CODE) {
        if (down & KEY_DUP) codeAt--;
        if (down & KEY_DDOWN) codeAt++;
        if (down & KEY_DLEFT) codeAt -= CODE_ROWS;
        if (down & KEY_DRIGHT) codeAt += CODE_ROWS;
        if (down & KEY_A) codeButton(p, 0);
        keepVisible();
    } else if (logicView == LU_VARS || logicView == LU_MEMORY) {
        if (down & (KEY_DUP | KEY_DLEFT)) listTop -= down & KEY_DUP ? 1 : 10;
        if (down & (KEY_DDOWN | KEY_DRIGHT)) listTop += down & KEY_DDOWN ? 1 : 10;
        int size = 0;
        if (logicView == LU_MEMORY) gameMemory(&game, logicCell, &size);
        int count = logicView == LU_VARS ? (p ? p->varCount : 0) : size;
        if (listTop > count - 8) listTop = count - 8;
        if (listTop < 0) listTop = 0;
    }
    if (!touched) return;
    if (logicView == LU_CODE) {
        if (px >= 252) codeButton(p, py / 24);
        else if (py >= 20) {
            int row = codeTop + (py - 20) / 20;
            if (row == codeAt) editLine(p);                     // a second tap writes it
            else if (row < codeLines) codeAt = row;
        }
    } else if (logicView == LU_ADD) {
        int i = (py - 4) / 18 * 2 + (px >= 160);
        if (py >= 4 && i >= 0 && i < TEMPLATE_COUNT) {
            int at = codeLines ? codeAt + 1 : 0;
            moveJumps(at, 1);
            memmove(codeLine[at + 1], codeLine[at], (codeLines - at) * CODE_WIDE);
            snprintf(codeLine[at], CODE_WIDE, "%s", TEMPLATES[i]);
            codeLines++;
            codeAt = at;
            joinCode(p);
            logicView = LU_CODE;
            keepVisible();
        } else if (py >= 4) logicView = LU_CODE;
    } else if (logicView == LU_LINKS) {
        if (py >= BAR_Y) { if (px >= 240) logicView = LU_CODE; return; }
        int x = (px + camX) / TILE, y = (py + camY) / TILE;
        if (p && x >= 0 && y >= 0 && x < game.w && y < game.h) gameProcLink(&game, p, y * game.w + x);
    } else if (py >= 208 && px >= 240) logicView = logicView == LU_VARS ? LU_CODE : LU_OFF;
    else if (logicView == LU_MESSAGE && py >= 208 && px < 90) {
        Message *m = gameMessage(&game, logicCell);
        if (m) askText(L("Message", "Message"), m->text, sizeof m->text, true);
    } else if (logicView == LU_VARS || logicView == LU_MEMORY) listTop += py < 104 ? -8 : 8;
}

// ---- drawing ----

// Each display's picture lives in a texture, tiled the way the graphics chip wants it.
#define SCREEN_TEX 256
static C3D_Tex screenTex[MAX_SCREENS];
static unsigned screenShown[MAX_SCREENS];
static int screenOwner[MAX_SCREENS];
static bool screenMade[MAX_SCREENS];
static Tex3DS_SubTexture screenPart[MAX_SCREENS];

static void drawScreen(int cell, float x, float y, float side, float depth) {
    const Screen *s = gameScreen(&game, cell);
    if (!s) return;
    int i = s - game.logic.screens;
    if (!screenMade[i]) {
        if (!C3D_TexInit(&screenTex[i], SCREEN_TEX, SCREEN_TEX, GPU_RGB565)) return;
        C3D_TexSetFilter(&screenTex[i], GPU_LINEAR, GPU_LINEAR);
        screenMade[i] = true;
        screenOwner[i] = 0;
    }
    if (screenOwner[i] != s->cell || screenShown[i] != s->version) {
        uint16_t *out = screenTex[i].data;
        memset(out, 0, SCREEN_TEX * SCREEN_TEX * 2);
        for (int py = 0; py < s->side; py++)
            for (int px = 0; px < s->side; px++) {
                int fine = (px & 1) | (py & 1) << 1 | (px & 2) << 1 | (py & 2) << 2 | (px & 4) << 2 | (py & 4) << 3;
                out[((py >> 3) * (SCREEN_TEX >> 3) + (px >> 3)) * 64 + fine] = s->pixel[py * s->side + px];
            }
        C3D_TexFlush(&screenTex[i]);
        screenOwner[i] = s->cell;
        screenShown[i] = s->version;
    }
    screenPart[i] = (Tex3DS_SubTexture){s->side, s->side, 0, 1, (float)s->side / SCREEN_TEX, 1 - (float)s->side / SCREEN_TEX};
    C2D_DrawImageAt((C2D_Image){&screenTex[i], &screenPart[i]}, x, y, depth, NULL, side / s->side, side / s->side);
}

static void valueText(const Proc *p, Value v, char *out, int size) {
    if (v.type == V_NUM) snprintf(out, size, "%.10g", v.num);
    else if (v.type == V_NULL) snprintf(out, size, "null");
    else if (v.type == V_STR) snprintf(out, size, "\"%.30s\"", p->pool + (int)v.num);
    else if (v.type == V_BUILD && game.kind[(int)v.num - 1] != CELL_EMPTY) snprintf(out, size, "%s", BLOCK_NAMES[settings.french][game.kind[(int)v.num - 1] - 1]);
    else if (v.type == V_ALLY || v.type == V_ENEMY || v.type == V_PLAYER) snprintf(out, size, "%s #%d", v.type == V_ENEMY ? "enemy" : "unit", (int)v.num);
    else snprintf(out, size, "[object]");
}

static void button(float x, float y, float w, float h, const char *label, u32 color) {
    pane(x, y, w, h);
    text(x + 6, y + h / 2 - 7, 0.42f, color, label);
}

// The range and links of a processor over the map.
static void drawLinks(int camX, int camY) {
    Proc *p = gameProc(&game, logicCell);
    if (!p) return;
    int size = gameSize(game.kind[logicCell] - 1);
    float cx = (logicCell % game.w + size * 0.5f) * TILE - camX, cy = (logicCell / game.w + 1 - size * 0.5f) * TILE - camY;
    C2D_DrawCircleSolid(cx, cy, 0.86f, gameProcRange(game.kind[logicCell]) * TILE, C2D_Color32(255, 211, 127, 25));
    for (int i = 0; i < p->linkCount; i++) {
        int cell = p->links[i];
        if (game.kind[cell] == CELL_EMPTY) continue;
        int across = gameSize(game.kind[cell] - 1);
        float x = cell % game.w * TILE - camX, y = (cell / game.w + 1 - across) * TILE - camY;
        frameRect(x, y, across * TILE, across * TILE, C2D_Color32(120, 220, 120, 230));
        char name[24];
        gameProcName(&game, p, i, name, sizeof name);
        C2D_DrawRectSolid(x, y - 8, 0.87f, 6 * strlen(name) + 4, 9, C2D_Color32(0, 0, 0, 170));
        text(x + 2, y - 10, 0.33f, C2D_Color32(120, 220, 120, 255), name);
    }
    C2D_DrawRectSolid(0, BAR_Y, 0.5f, 320, 240 - BAR_Y, C2D_Color32(14, 14, 16, 255));
    text(8, BAR_Y + 11, 0.4f, ACCENT, L("Tap a block to link it", "Touche un bloc pour le lier"));
    button(240, BAR_Y + 2, 76, 32, L("Back", "Retour"), WHITE);
}

// The full touch screen, over the map.
static void drawLogic(void) {
    if (game.kind[logicCell] == CELL_EMPTY) { logicView = LU_OFF; return; }
    C2D_DrawRectSolid(0, 0, 0.4f, 320, 240, C2D_Color32(14, 14, 16, 255));
    char line[96];
    const char *block = BLOCK_NAMES[settings.french][game.kind[logicCell] - 1];
    if (logicView == LU_CODE) {
        Proc *p = gameProc(&game, logicCell);
        snprintf(line, sizeof line, L("%s: %d lines, %d links", "%s : %d lignes, %d liens"), block, codeLines, p ? p->linkCount : 0);
        text(4, 3, 0.42f, ACCENT, line);
        for (int row = 0; row < CODE_ROWS && codeTop + row < codeLines; row++) {
            int i = codeTop + row, index = 0;
            for (int k = 0; k < i; k++) index += isStatement(codeLine[k]);
            float y = 20 + 20 * row;
            if (i == codeAt) C2D_DrawRectSolid(0, y, 0.45f, 250, 20, C2D_Color32(70, 60, 30, 255));
            if (isStatement(codeLine[i])) snprintf(line, sizeof line, "%d", index);
            else line[0] = 0;
            text(3, y + 4, 0.35f, GRAY, line);
            snprintf(line, sizeof line, "%.38s", codeLine[i]);
            text(24, y + 3, 0.4f, WHITE, line);
        }
        if (!codeLines) text(24, 40, 0.42f, GRAY, L("Empty: add an instruction", "Vide : ajoute une instruction"));
        const char *labels[] = {L("Edit", "Écrire"), L("Add", "Ajouter"), L("Delete", "Suppr."), L("Up", "Monter"), L("Down", "Desc."),
                                L("Links", "Liens"), L("Vars", "Valeurs"), L("Load", "Ouvrir"), L("Save", "Garder"), L("Close", "Fermer")};
        for (int i = 0; i < 10; i++) button(252, i * 24, 68, 23, labels[i], i == 9 ? ACCENT : WHITE);
    } else if (logicView == LU_ADD) {
        for (int i = 0; i < TEMPLATE_COUNT; i++) {
            char name[16];
            sscanf(TEMPLATES[i], "%15s", name);
            button(i % 2 * 160 + 4, 4 + i / 2 * 18, 152, 17, name, WHITE);
        }
    } else if (logicView == LU_VARS) {
        Proc *p = gameProc(&game, logicCell);
        for (int row = 0; p && row < 10 && listTop + row < p->varCount; row++) {
            const LogicVar *v = &p->vars[listTop + row];
            if (v->name[0] == 1) continue;
            char value[48];
            valueText(p, v->value, value, sizeof value);
            snprintf(line, sizeof line, "%.20s = %s", v->name, value);
            text(6, 6 + 20 * row, 0.42f, v->fixed ? GRAY : WHITE, line);
        }
        button(240, 208, 76, 30, L("Back", "Retour"), ACCENT);
    } else if (logicView == LU_MEMORY) {
        int size;
        const double *m = gameMemory(&game, logicCell, &size);
        text(200, 6, 0.4f, ACCENT, block);
        for (int row = 0; m && row < 10 && listTop + row < size; row++) {
            snprintf(line, sizeof line, "[%d]  %.10g", listTop + row, m[listTop + row]);
            text(6, 6 + 20 * row, 0.42f, WHITE, line);
        }
        button(240, 208, 76, 30, L("Close", "Fermer"), ACCENT);
    } else if (logicView == LU_MESSAGE) {
        const Message *m = gameMessage(&game, logicCell);
        text(8, 6, 0.42f, ACCENT, block);
        text(8, 26, 0.45f, WHITE, m && m->text[0] ? m->text : L("(empty)", "(vide)"));
        button(4, 208, 86, 30, L("Write", "Écrire"), WHITE);
        button(240, 208, 76, 30, L("Close", "Fermer"), ACCENT);
    } else if (logicView == LU_SCREEN) {
        const Screen *s = gameScreen(&game, logicCell);
        float side = s && s->side == 80 ? 240 : SCREEN_SIDE;
        drawScreen(logicCell, (240 - side) / 2, (240 - side) / 2, side, 0.6f);
        button(240, 208, 76, 30, L("Close", "Fermer"), ACCENT);
    }
}
