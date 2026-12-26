// The card of a block: the game's description, and what the block does in this port.
// Included by main.c. GPL-3.0.
#include "info_gen.h"

#define INFO_W 372

// Wrapped text; returns the line under it.
static float wrapped(float x, float y, float size, u32 color, const char *str, float wide) {
    char line[256] = "";
    size_t used = 0;          // the texts are far shorter than a line buffer
    while (*str) {
        size_t word = strcspn(str, " \n");
        char tried[256];
        snprintf(tried, sizeof tried, "%s%s%.*s", line, used ? " " : "", (int)word, str);
        C2D_Text t;
        float w = 0, h = 0;
        C2D_TextFontParse(&t, font, textBuf, tried);
        C2D_TextGetDimensions(&t, size, size, &w, &h);
        if (used && w > wide) {                       // the word opens the next line
            text(x, y, size, color, line);
            y += size * 30;
            line[0] = 0;
            used = 0;
            continue;
        }
        used = snprintf(line, sizeof line, "%s", tried);
        if (used >= sizeof line) used = sizeof line - 1;
        str += word;
        if (*str == '\n') {
            text(x, y, size, color, line);
            y += size * 30;
            line[0] = 0;
            used = 0;
        }
        while (*str == ' ' || *str == '\n') str++;
    }
    if (used) { text(x, y, size, color, line); y += size * 30; }
    return y;
}
static float paragraph(float x, float y, float size, u32 color, const char *str) {
    return wrapped(x, y, size, color, str, INFO_W);
}

// An item and a number beside it; returns where the next one goes.
static float amount(C2D_SpriteSheet sheet, float x, float y, int item, const char *label) {
    sprite(sheet, SPR_ITEM[item - 1], x + 5, y + 7, 0, 0.7f, NULL);
    text(x + 12, y, 0.4f, WHITE, label);
    return x + 16 + 6.5f * strlen(label) + 8;
}

// "2 coal > 1 graphite  1.5 s"
static void recipe(C2D_SpriteSheet sheet, float y, const int *items, const int *counts, int inputs, int out, int ticks) {
    float x = 14;
    char line[24];
    for (int i = 0; i < inputs; i++) {
        if (!counts[i]) continue;
        snprintf(line, sizeof line, "%d", counts[i]);
        x = amount(sheet, x, y, items[i], line);
    }
    text(x, y, 0.4f, GRAY, ">");
    x += 14;
    if (out) x = amount(sheet, x, y, out, "1");
    snprintf(line, sizeof line, "%g s", ticks / 60.0);
    text(x + 4, y, 0.4f, GRAY, line);
}

static void ammoRow(C2D_SpriteSheet sheet, float y, const AmmoDef *ammo, int count) {
    float x = 14;
    text(x, y, 0.4f, GRAY, L("Damage:", "Dégâts :"));
    x += 58;
    for (int i = 0; i < count; i++) {
        char line[24];
        snprintf(line, sizeof line, "%g", ammo[i].damage);
        x = amount(sheet, x, y, ammo[i].item, line);
    }
}

static void powerLine(float y, bool makes, float perTick) {
    char line[48];
    snprintf(line, sizeof line, makes ? L("Power made: %g/s", "Courant produit : %g/s") : L("Power used: %g/s", "Courant utilisé : %g/s"),
             (double)(float)(perTick * 60));
    text(14, y, 0.4f, ACCENT, line);
}

static const char *const UNIT_NAME[UNIT_TYPES] = {"Dagger", "Mace", "Flare", "Crawler", "Zenith", "Nova", "Atrax", "Spiroct",
    "Fortress", "Horizon", "Pulsar", "Poly", "Mega", "Quad", "Oct", "Quasar", "Vela", "Corvus", "Antumbra", "Eclipse", "Scepter",
    "Reign", "Arkyid", "Toxopid", "Risso", "Minke", "Bryde", "Sei", "Omura", "Retusa", "Oxynoe", "Cyerce", "Aegires", "Navanax",
    "Mono"};

static void planRange(int kind, int *first, int *count) {
    switch (kind) {
    case CELL_FACTORY: *first = GROUND_PLAN; *count = GROUND_PLANS; break;
    case CELL_AIR: *first = AIR_PLAN; *count = AIR_PLANS; break;
    case CELL_NAVAL: *first = NAVAL_PLAN; *count = NAVAL_PLANS; break;
    case CELL_ADDITIVE: *first = ADDITIVE_PLAN; *count = ADDITIVE_PLANS; break;
    case CELL_MULTI: *first = MULTIPLICATIVE_PLAN; *count = MULTIPLICATIVE_PLANS; break;
    case CELL_EXPONENTIAL: *first = EXPONENTIAL_PLAN; *count = EXPONENTIAL_PLANS; break;
    case CELL_SHIPFAB: *first = SHIPFAB_PLAN; *count = SHIPFAB_PLANS; break;
    case CELL_MECHFAB: *first = MECHFAB_PLAN; *count = MECHFAB_PLANS; break;
    case CELL_TANKREFAB: *first = TANKREFAB_PLAN; *count = TANKREFAB_PLANS; break;
    case CELL_MECHREFAB: *first = MECHREFAB_PLAN; *count = MECHREFAB_PLANS; break;
    case CELL_PRIMEREFAB: *first = PRIMEREFAB_PLAN; *count = PRIMEREFAB_PLANS; break;
    case CELL_TANKASSEMBLER: *first = TANKASSEMBLER_PLAN; *count = TANKASSEMBLER_PLANS; break;
    case CELL_SHIPASSEMBLER: *first = SHIPASSEMBLER_PLAN; *count = SHIPASSEMBLER_PLANS; break;
    case CELL_MECHASSEMBLER: *first = MECHASSEMBLER_PLAN; *count = MECHASSEMBLER_PLANS; break;
    case CELL_SHIPREFAB: *first = SHIPREFAB_PLAN; *count = SHIPREFAB_PLANS; break;
    case CELL_TANKFAB: *first = TANKFAB_PLAN; *count = TANKFAB_PLANS; break;
    default: *first = TETRATIVE_PLAN; *count = TETRATIVE_PLANS; break;
    }
}

// What the numbers of this block are, under its description.
static void blockFacts(C2D_SpriteSheet sheet, int tool, float y) {
    char line[96];
    int kind = tool + 1;
    if (kind >= CELL_WAVE && kind <= CELL_FORESHADOW) {      // the later turrets
        static const float REACH[9] = {WAVE_RANGE, TSUNAMI_RANGE, PARALLAX_RANGE, SEGMENT_RANGE, SWARMER_RANGE,
                                       CYCLONE_RANGE, SPECTRE_RANGE, MELTDOWN_RANGE, FORESHADOW_RANGE};
        snprintf(line, sizeof line, L("Range: %d tiles", "Portée : %d cases"), (int)(REACH[kind - CELL_WAVE] + 0.5f));
        text(14, y, 0.4f, WHITE, line);
        y += 15;
        if (kind == CELL_WAVE || kind == CELL_TSUNAMI) text(14, y, 0.4f, GRAY, L("Fed a liquid: pushes, slows, tars or burns.", "Alimentée en liquide : repousse, ralentit ou brûle."));
        else if (kind == CELL_PARALLAX) { text(14, y, 0.4f, GRAY, L("Targets: air", "Cibles : air")); powerLine(y + 15, false, PARALLAX_POWER); }
        else if (kind == CELL_SEGMENT) { text(14, y, 0.4f, GRAY, L("Shoots enemy bullets down.", "Détruit les tirs ennemis.")); powerLine(y + 15, false, SEGMENT_POWER); }
        else if (kind == CELL_MELTDOWN) powerLine(y, false, MELTDOWN_POWER);
        else {
            const ShellDef *a = kind == CELL_SWARMER ? SWARMER_AMMO : kind == CELL_CYCLONE ? CYCLONE_AMMO : SPECTRE_AMMO;
            int count = kind == CELL_SWARMER ? SWARMER_AMMOS : kind == CELL_CYCLONE ? CYCLONE_AMMOS : SPECTRE_AMMOS;
            float x = 14;
            text(x, y, 0.4f, GRAY, L("Damage:", "Dégâts :"));
            x += 58;
            for (int i = 0; kind != CELL_FORESHADOW && i < count; i++) {
                snprintf(line, sizeof line, "%g", a[i].damage + a[i].splash);
                x = amount(sheet, x, y, a[i].item, line);
            }
            if (kind == CELL_FORESHADOW) {
                snprintf(line, sizeof line, "%g", FORESHADOW_DAMAGE);
                amount(sheet, x, y, ITEM_SURGE, line);
                powerLine(y + 15, false, FORESHADOW_POWER);
            }
        }
    } else if (kind == CELL_BREACH || kind == CELL_DIFFUSE || (kind >= CELL_SUBLIMATE && kind <= CELL_MALIGN)) {
        const ErTurret *e = kind >= CELL_SUBLIMATE ? &ER_TURRET[kind - CELL_SUBLIMATE] : NULL;
        float range = e ? e->range : kind == CELL_BREACH ? BREACH_RANGE : DIFFUSE_RANGE;
        const char *aims = !e || (e->air && e->ground) ? L("ground and air", "sol et air") : e->air ? L("air", "air") : L("ground", "sol");
        snprintf(line, sizeof line, L("Range: %d tiles   Targets: %s", "Portée : %d cases   Cibles : %s"), (int)(range + 0.5f), aims);
        text(14, y, 0.4f, WHITE, line);
        y += 15;
        if (!e) ammoRow(sheet, y, kind == CELL_BREACH ? BREACH_AMMO : DIFFUSE_AMMO, kind == CELL_BREACH ? BREACH_AMMOS : DIFFUSE_AMMOS);
        else {
            if (e->ammo[0].item && !e->liquid_ammo) { ammoRow(sheet, y, e->ammo, e->ammos); y += 16; }
            if (e->liquid_ammo) { text(14, y, 0.4f, WHITE, L("Burns ozone or cyanogen", "Brûle de l'ozone ou du cyanogène")); y += 15; }
            if (e->fluid) {
                text(14, y, 0.4f, WHITE, e->fluid == FLUID_WATER ? L("Needs water", "Demande de l'eau") : L("Needs nitrogen", "Demande de l'azote"));
                y += 15;
            }
            if (e->heat) { snprintf(line, sizeof line, L("Needs heat: %d", "Demande de la chaleur : %d"), e->heat); text(14, y, 0.4f, WHITE, line); y += 15; }
            if (e->power > 0) powerLine(y, false, e->power);
        }
    } else if (isTurret(kind)) {
        float range = kind == CELL_DUO ? DUO_RANGE : kind == CELL_SCATTER ? SCATTER_RANGE : kind == CELL_SCORCH ? SCORCH_RANGE
                    : kind == CELL_HAIL ? HAIL_RANGE : kind == CELL_SALVO ? SALVO_RANGE : kind == CELL_ARC ? ARC_RANGE
                    : kind == CELL_LANCER ? LANCER_RANGE : kind == CELL_RIPPLE ? RIPPLE_RANGE : FUSE_RANGE;
        const char *aims = kind == CELL_SCATTER ? L("air", "air") : kind == CELL_DUO || kind == CELL_SALVO || kind == CELL_FUSE
                         ? L("ground and air", "sol et air") : L("ground", "sol");
        snprintf(line, sizeof line, L("Range: %d tiles   Targets: %s", "Portée : %d cases   Cibles : %s"), (int)(range + 0.5f), aims);
        text(14, y, 0.4f, WHITE, line);
        y += 15;
        if (kind == CELL_DUO) ammoRow(sheet, y, DUO_AMMO, 3);
        else if (kind == CELL_HAIL) ammoRow(sheet, y, HAIL_AMMO, HAIL_AMMOS);
        else if (kind == CELL_SALVO) ammoRow(sheet, y, SALVO_AMMO, SALVO_AMMOS);
        else if (kind == CELL_RIPPLE) ammoRow(sheet, y, RIPPLE_AMMO, RIPPLE_AMMOS);
        else if (kind == CELL_FUSE) ammoRow(sheet, y, FUSE_AMMO, FUSE_AMMOS);
        else if (kind == CELL_SCATTER) {
            float x = 14;
            text(x, y, 0.4f, GRAY, L("Damage:", "Dégâts :"));
            x += 58;
            for (int i = 0; i < 3; i++) {
                snprintf(line, sizeof line, "%g", FLAK[i].damage + FLAK[i].splash);
                x = amount(sheet, x, y, FLAK[i].item, line);
            }
        } else if (kind == CELL_SCORCH) {
            snprintf(line, sizeof line, "%g", SCORCH_DAMAGE);
            text(14, y, 0.4f, GRAY, L("Damage:", "Dégâts :"));
            amount(sheet, 72, y, ITEM_COAL, line);
        } else powerLine(y, false, kind == CELL_ARC ? ARC_POWER : LANCER_POWER);
    } else if (isDrill(kind)) {
        float time = tool == TOOL_BLASTDRILL ? BLASTDRILL_TIME : tool == TOOL_LDRILL ? LDRILL_TIME : tool == TOOL_PDRILL ? PDRILL_TIME : DRILL_TIME;
        int size = gameSize(tool);
        snprintf(line, sizeof line, L("Copper on a full patch: %.2f/s (more with water)", "Cuivre sur un gisement plein : %.2f/s (plus avec de l'eau)"),
                 60.0 * size * size / (time + DRILL_HARDNESS_TIME));
        text(14, y, 0.4f, WHITE, line);
        if (tool == TOOL_LDRILL || tool == TOOL_BLASTDRILL) powerLine(y + 16, false, tool == TOOL_LDRILL ? 1.1f : 3);
    } else if (kind == CELL_PRESS) {
        recipe(sheet, y, (int[]){ITEM_COAL}, (int[]){PRESS_COAL}, 1, ITEM_GRAPHITE, PRESS_TIME);
    } else if (isCrafter(kind)) {                            // whatever the recipe says
        const Recipe *r = &RECIPES[RECIPE_OF[tool]];
        static const char *const LIQUID[2][FLUID_COUNT] = {{"", "water", "oil", "slag", "cryofluid", "hydrogen", "ozone", "cyanogen", "nitrogen", "arkycite"},
                                                           {"", "eau", "pétrole", "scories", "cryofluide", "hydrogène", "ozone", "cyanogène", "azote", "arkycite"}};
        int inputs = 0;
        while (inputs < 4 && r->in[inputs]) inputs++;
        if (r->out) {
            if (inputs) recipe(sheet, y, r->in, r->need, inputs, r->out, r->ticks);
            else {
                snprintf(line, sizeof line, L("Makes one every %.1f s:", "En produit un toutes les %.1f s :"), r->ticks / 60.0);
                text(14, y, 0.4f, WHITE, line);
                sprite(sheet, SPR_ITEM[r->out - 1], 190, y + 8, 0, 0.7f, NULL);
            }
            y += 15;
        } else if (inputs || r->results) {
            float x = 14;
            for (int i = 0; i < inputs; i++) {
                snprintf(line, sizeof line, "%d", r->need[i]);
                x = amount(sheet, x, y, r->in[i], line);
            }
            if (r->results) text(x + 4, y, 0.4f, WHITE, L("gives one of:", "donne l'un de :"));
            for (int i = 0; i < r->results; i++) sprite(sheet, SPR_ITEM[r->result[i] - 1], x + 100 + i * 16, y + 8, 0, 0.7f, NULL);
            y += 15;
        }
        if (r->fluid) {
            snprintf(line, sizeof line, L("Uses %s: %.0f/s", "Consomme (%s) : %.0f/s"), LIQUID[settings.french][r->fluid], r->use * 60);
            text(14, y, 0.4f, GRAY, line);
            y += 15;
        }
        if (r->made) {
            snprintf(line, sizeof line, L("Makes %s: %.0f/s", "Produit (%s) : %.0f/s"), LIQUID[settings.french][r->made], r->rate * 60);
            text(14, y, 0.4f, WHITE, line);
            y += 15;
        }
        powerLine(y, false, r->power);
    } else if (kind == CELL_THERMAL) {
        powerLine(y, true, THERMAL_POWER);
        text(14, y + 16, 0.4f, GRAY, L("Only on hot floors: more heat, more power.", "Sur sol chaud seulement : plus de chaleur, plus de courant."));
    } else if (kind == CELL_DIODE) {
        text(14, y, 0.4f, GRAY, L("Battery charge flows one way, towards its arrow.", "La charge des batteries ne passe que dans le sens de la flèche."));
    } else if (kind == CELL_RADAR) {
        powerLine(y, false, RADAR_POWER);
        text(14, y + 16, 0.4f, GRAY, L("Uncovers the fog far around it.", "Dissipe le brouillard loin autour de lui."));
    } else if (kind == CELL_MICRO || kind == CELL_LOGIC || kind == CELL_HYPER) {
        snprintf(line, sizeof line, L("%d instructions/s, reach %d", "%d instructions/s, portée %d"),
                 (kind == CELL_MICRO ? 2 : kind == CELL_LOGIC ? 8 : 25) * 60, (int)gameProcRange(kind));
        text(14, y, 0.4f, GRAY, line);
        text(14, y + 16, 0.4f, GRAY, L("Tap it while building to program it.", "Touche-le en construction pour le programmer."));
    } else if (kind == CELL_MEMCELL || kind == CELL_MEMBANK) {
        snprintf(line, sizeof line, L("%d numbers", "%d nombres"), kind == CELL_MEMCELL ? 64 : MEMORY_BANK);
        text(14, y, 0.4f, GRAY, line);
    } else if (kind == CELL_DISPLAY || kind == CELL_BIGDISPLAY) {
        snprintf(line, sizeof line, "%d x %d", kind == CELL_DISPLAY ? 80 : SCREEN_SIDE, kind == CELL_DISPLAY ? 80 : SCREEN_SIDE);
        text(14, y, 0.4f, GRAY, line);
    } else if (kind == CELL_DIFF || kind == CELL_RTG || kind == CELL_REACTOR || kind == CELL_IMPACT) {
        powerLine(y, true, kind == CELL_DIFF ? DIFF_POWER : kind == CELL_RTG ? RTG_POWER : kind == CELL_REACTOR ? REACTOR_POWER : IMPACT_POWER);
        text(14, y + 15, 0.4f, GRAY, kind == CELL_DIFF ? L("Burns pyratite, cooled with cryofluid.", "Brûle de la pyratite, refroidi au cryofluide.")
             : kind == CELL_RTG ? L("Fed with thorium or phase fabric.", "Alimenté en thorium ou tissu de phase.")
             : kind == CELL_REACTOR ? L("Thorium. Explodes without cryofluid!", "Thorium. Explose sans cryofluide !")
             : L("Blast compound, cryofluid and power.", "Composé explosif, cryofluide et courant."));
    } else if (kind == CELL_FOUNDATION || kind == CELL_NUCLEUS) {
        snprintf(line, sizeof line, L("Place on your core. Holds %d of each.", "À poser sur le noyau. Stocke %d de chaque."), kind == CELL_NUCLEUS ? 13000 : 9000);
        text(14, y, 0.4f, WHITE, line);
    } else if (kind == CELL_ADVPAD) {
        text(14, y, 0.4f, WHITE, L("Sends 100 items to the campaign reserve.", "Envoie 100 objets dans la réserve de campagne."));
        text(14, y + 15, 0.4f, GRAY, L("Needs oil.", "Consomme du pétrole."));
        powerLine(y + 30, false, ADVPAD_POWER);
    } else if (kind == CELL_LANDPAD) {
        text(14, y, 0.4f, WHITE, L("Brings 100 items back from the reserve.", "Fait revenir 100 objets de la réserve."));
        text(14, y + 15, 0.4f, GRAY, L("Touch it to choose. Needs water.", "Toucher pour choisir. Consomme de l'eau."));
    } else if (kind == CELL_MASSDRIVER) {
        text(14, y, 0.4f, WHITE, L("Place the sender, then the receiver.", "Poser l'émetteur, puis le récepteur."));
        powerLine(y + 15, false, DRIVER_POWER);
    } else if (kind == CELL_ACCELERATOR) {
        text(14, y, 0.4f, WHITE, L("Paid by the core and the reserve.", "Payé par le noyau et la réserve."));
        powerLine(y + 15, false, ACCELERATOR_POWER);
    } else if (kind == CELL_BIGSOLAR) powerLine(y, true, BIGSOLAR_POWER);
    else if (kind == CELL_SURGETOWER) {
        snprintf(line, sizeof line, L("Range: %g tiles", "Portée : %g cases"), SURGETOWER_RANGE);
        text(14, y, 0.4f, WHITE, line);
    } else if (kind == CELL_RPUMP || kind == CELL_IPUMP) {
        snprintf(line, sizeof line, L("Liquid: %.0f/s", "Liquide : %.0f/s"), (kind == CELL_RPUMP ? RPUMP_RATE : IPUMP_RATE) * 60);
        text(14, y, 0.4f, WHITE, line);
        powerLine(y + 15, false, kind == CELL_RPUMP ? RPUMP_POWER : IPUMP_POWER);
    } else if (kind == CELL_DOOR || kind == CELL_BIGDOOR) {
        text(14, y, 0.4f, WHITE, L("In build mode, touch it to open or shut it.", "En mode build, la toucher pour l'ouvrir ou la fermer."));
    } else if (kind >= CELL_MENDPRO && kind <= CELL_REPAIRTURRET) {
        static const float REACH[6] = {MENDPRO_RANGE, OVERDRIVE_RANGE, DOME_RANGE, FORCE_RADIUS, POINT_RANGE, REPAIRTURRET_RANGE};
        static const float USE[6] = {MENDPRO_POWER, OVERDRIVE_POWER, DOME_POWER, FORCE_POWER, POINT_POWER, REPAIRTURRET_POWER};
        snprintf(line, sizeof line, L("Range: %d tiles", "Portée : %d cases"), (int)(REACH[kind - CELL_MENDPRO] + 0.5f));
        text(14, y, 0.4f, WHITE, line);
        powerLine(y + 15, false, USE[kind - CELL_MENDPRO]);
    } else if (kind == CELL_KILN) {
        recipe(sheet, y, (int[]){ITEM_LEAD, ITEM_SAND}, (int[]){KILN_LEAD, KILN_SAND}, 2, ITEM_METAGLASS, KILN_TIME);
        powerLine(y + 15, false, KILN_POWER);
    } else if (kind == CELL_SMELTER) {
        recipe(sheet, y, (int[]){ITEM_COAL, ITEM_SAND}, (int[]){SMELTER_COAL, SMELTER_SAND}, 2, ITEM_SILICON, SMELTER_TIME);
        powerLine(y + 15, false, SMELTER_POWER);
    } else if (isFactory(kind)) {
        int first, count;
        planRange(kind, &first, &count);
        const UnitPlan *p = &PLANS[first];
        if (factoryChoices(kind)) {                          // each unit has its own price
            for (int i = first; i < first + count; i++, y += 15) {
                p = &PLANS[i];
                text(14, y, 0.4f, ACCENT, UNIT_NAME[p->to]);
                float x = 82;
                for (int k = 0; k < 4; k++) {
                    if (!p->amount[k]) continue;
                    snprintf(line, sizeof line, "%d", p->amount[k]);
                    x = amount(sheet, x, y, p->item[k], line);
                }
                snprintf(line, sizeof line, "%d s", p->ticks / 60);
                if (i >= TANKASSEMBLER_PLAN) {               // an assembler: units and great walls
                    int unit, units, wall, walls;
                    gameAssemblyOf(i, &unit, &units, &wall, &walls);
                    snprintf(line, sizeof line, "%d %s + %d %s", units, UNIT_NAME[unit], walls, BLOCK_NAMES[settings.french][wall]);
                    y += 13;
                    text(20, y, 0.36f, WHITE, line);
                } else
                text(x + 4, y, 0.4f, GRAY, line);
            }
        } else {                                             // one price for every upgrade
            float x = 14;
            for (int k = 0; k < 4; k++) {
                if (!p->amount[k]) continue;
                snprintf(line, sizeof line, "%d", p->amount[k]);
                x = amount(sheet, x, y, p->item[k], line);
            }
            snprintf(line, sizeof line, "%d s", p->ticks / 60);
            text(x + 4, y, 0.4f, GRAY, line);
            y += 15;
            for (int i = first; i < first + count; i++) {
                const UnitPlan *q = &PLANS[i];
                int n = i - first;
                snprintf(line, sizeof line, "%s > %s", UNIT_NAME[q->from], UNIT_NAME[q->to]);
                text(14 + n % 2 * 150, y + n / 2 * 13, 0.36f, ACCENT, line);
            }
            y += (count + 1) / 2 * 13;
        }
        if (p->liquid > 0) {
            snprintf(line, sizeof line, L("Uses cryofluid: %.0f/s", "Consomme du cryofluide : %.0f/s"), p->liquid * 60);
            text(14, y, 0.4f, GRAY, line);
            y += 15;
        }
        powerLine(y, false, p->power);
    } else if (isBelt(kind)) {
        snprintf(line, sizeof line, L("Carries %.1f items/s", "Transporte %.1f objets/s"), BLOCKS[tool].speed * 60 / 0.4f);
        text(14, y, 0.4f, WHITE, line);
    } else if (kind == CELL_CONTAINER || kind == CELL_VAULT) {
        snprintf(line, sizeof line, L("Holds %d of each item", "Contient %d de chaque objet"), kind == CELL_VAULT ? VAULT_CAPACITY : CONTAINER_CAPACITY);
        text(14, y, 0.4f, WHITE, line);
    } else if (kind == CELL_BATTERY || kind == CELL_BIGBATTERY) {
        snprintf(line, sizeof line, L("Stores %g power", "Stocke %g de courant"), kind == CELL_BATTERY ? BATTERY_CAPACITY : BIG_BATTERY_CAPACITY);
        text(14, y, 0.4f, ACCENT, line);
    } else if (kind == CELL_NODE || kind == CELL_BIGNODE) {
        snprintf(line, sizeof line, L("Range: %g tiles", "Portée : %g cases"), kind == CELL_NODE ? NODE_RANGE : BIG_NODE_RANGE);
        text(14, y, 0.4f, WHITE, line);
    } else if (kind == CELL_BRIDGE || kind == CELL_BCONDUIT || kind == CELL_PHBRIDGE || kind == CELL_PHCONDUIT) {
        snprintf(line, sizeof line, L("Spans %d tiles. Place two in a line.", "Portée %d cases. En poser deux alignés."),
                 kind == CELL_PHBRIDGE || kind == CELL_PHCONDUIT ? PHASE_RANGE : BRIDGE_RANGE);
        text(14, y, 0.4f, WHITE, line);
    } else if (kind == CELL_SORTER || kind == CELL_INVSORTER || kind == CELL_UNLOADER) {
        text(14, y, 0.4f, WHITE, L("In build mode, touch it to pick its item.", "En mode build, le toucher pour choisir l'objet."));
    } else if (kind == CELL_SOLAR) powerLine(y, true, SOLAR_POWER);
    else if (kind == CELL_GENERATOR) powerLine(y, true, GENERATOR_POWER);
    else if (kind == CELL_STEAM) powerLine(y, true, STEAM_POWER);
    else if (kind == CELL_MENDER) {
        snprintf(line, sizeof line, L("Range: %g tiles", "Portée : %g cases"), MENDER_RANGE);
        text(14, y, 0.4f, WHITE, line);
        powerLine(y + 15, false, MENDER_POWER);
    } else if (kind == CELL_PUMP) {
        snprintf(line, sizeof line, L("Water: %.1f/s", "Eau : %.1f/s"), PUMP_RATE * 60);
        text(14, y, 0.4f, WHITE, line);
    }
}

// The whole card, on the top screen.
static void drawInfo(C2D_SpriteSheet sheet, int tool, const int *have) {
    char line[96];
    C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32(0, 0, 0, 255));
    blockThumb(sheet, tool, 30, 26, 40);
    text(58, 8, 0.6f, ACCENT, BLOCK_NAMES[settings.french][tool]);
    int size = gameSize(tool);
    int length = snprintf(line, sizeof line, L("Health %d   Size %dx%d", "Vie %d   Taille %dx%d"), BLOCKS[tool].health, size, size);
    if (BLOCKS[tool].buildTicks >= 6)                      // not for what is all but instant
        snprintf(line + length, sizeof line - length, L("   Built in %.1f s", "   Construit en %.1f s"), BLOCKS[tool].buildTicks / 60.0);
    text(58, 30, 0.4f, GRAY, line);
    float y = paragraph(14, 52, 0.42f, WHITE, BLOCK_INFO[settings.french][tool]);
    blockFacts(sheet, tool, y + 6 < 158 ? y + 6 : 158);
    text(14, 205, 0.4f, GRAY, L("Cost:", "Coût :"));
    drawCost(sheet, 58, 205, BLOCKS[tool].cost, have, 5);
}
