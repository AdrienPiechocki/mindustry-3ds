// What keeps the enemy base going: its belts, pipes and power lines, from tools/supply.py. Included by attack.inc.
// Buildings are known by their place in the map's list, which does not move when others fall.
enum { NEED_POWER = 1, NEED_ITEM = 2, NEED_LIQUID = 4, GIVE_ITEM = 8, GIVE_POWER = 16, GIVE_LIQUID = 32 };
#define AMMO_LASTS 40                             // half seconds an enemy turret goes on for once cut off

static uint16_t fileOf[MAX_FOES];                 // for each enemy building, its place in the list
static struct {
    const Game *of;
    int count, added, wait, walk, head, tail;     // walk: the one under way, or -1
    uint8_t *next;
    uint8_t *flags, *has, *stock, *alive;
    int *first;                                   // links leaving each building
    uint16_t *to, *queue;
    uint8_t *what;
    bool dirty;
} supply;

static void supplyDrop(void) {
    free(supply.flags); free(supply.has); free(supply.next); free(supply.stock); free(supply.alive);
    free(supply.first); free(supply.to); free(supply.what); free(supply.queue);
    memset(&supply, 0, sizeof supply);
}

static void supplyReset(void) { supplyDrop(); }

// The walks, one kind of link after another: current depends on fuel, and drills on current.
static const struct { int what, bit, give; } WALKS[5] = {
    {0, NEED_ITEM, GIVE_ITEM}, {2, NEED_POWER, GIVE_POWER}, {0, NEED_ITEM, GIVE_ITEM},
    {2, NEED_POWER, GIVE_POWER}, {1, NEED_LIQUID, GIVE_LIQUID}};

static void supplySeed(void) {
    int bit = WALKS[supply.walk].bit, give = WALKS[supply.walk].give;
    supply.head = supply.tail = 0;
    for (int n = 0; n < supply.count; n++) {
        supply.next[n] &= ~bit;
        uint8_t f = supply.flags[n];
        if (!(f & give) || !supply.alive[n]) continue;
        // a drill or a pump without current gives nothing, nor a generator without fuel
        if (bit != NEED_POWER && (f & NEED_POWER) && !(supply.next[n] & NEED_POWER)) continue;
        if (bit == NEED_POWER && (f & NEED_ITEM) && !(supply.next[n] & NEED_ITEM)) continue;
        supply.next[n] |= bit;
        supply.queue[supply.tail++] = n;
    }
}

// Goes on with the walks for at most `budget` buildings; true once they are all done.
static bool supplyWalk(int budget) {
    while (supply.walk < 5) {
        int what = WALKS[supply.walk].what, bit = WALKS[supply.walk].bit;
        while (supply.head < supply.tail) {
            if (budget-- <= 0) return false;
            int n = supply.queue[supply.head++];
            for (int i = supply.first[n]; i < supply.first[n + 1]; i++) {
                int m = supply.to[i];
                if (supply.what[i] != what || !supply.alive[m] || (supply.next[m] & bit)) continue;
                supply.next[m] |= bit;
                supply.queue[supply.tail++] = m;
            }
        }
        if (++supply.walk < 5) {
            supplySeed();
            budget -= supply.count / 16;
        }
    }
    memcpy(supply.has, supply.next, supply.count);
    supply.walk = -1;
    return true;
}

static void supplyStart(void) {
    memset(supply.next, NEED_POWER, supply.count);         // at first as if there were current
    supply.walk = 0;
    supplySeed();
}

// Called once all the map's buildings are in: `links` holds (from, to, kind) triples.
void gameSetSupply(Game *g, const uint8_t *flags, int count, const uint16_t *links, int linkCount) {
    supplyDrop();
    if (count <= 0 || count > MAX_FOES) return;
    supply.flags = malloc(count); supply.has = malloc(count); supply.next = malloc(count); supply.stock = malloc(count); supply.alive = calloc(count, 1);
    supply.first = calloc(count + 1, sizeof(int)); supply.queue = malloc(count * sizeof(uint16_t));
    supply.to = malloc((2 * (size_t)linkCount + 1) * sizeof(uint16_t)); supply.what = malloc(2 * (size_t)linkCount + 1);
    if (!supply.flags || !supply.has || !supply.next || !supply.stock || !supply.alive || !supply.first || !supply.queue || !supply.to || !supply.what) {
        supplyDrop();                                      // no memory: the base stays supplied
        return;
    }
    memcpy(supply.flags, flags, count);
    memset(supply.stock, AMMO_LASTS, count);
    supply.count = count;
    supply.of = g;
    for (int i = 0; i < g->foeCount; i++) if (fileOf[i] < count) supply.alive[fileOf[i]] = 1;
    for (int pass = 0; pass < 2; pass++) {                 // count the links of each, then place them
        for (int i = 0; i < linkCount; i++) {
            int a = links[3 * i], b = links[3 * i + 1], what = links[3 * i + 2];
            if (a >= count || b >= count) continue;
            for (int way = 0; way < (what == 2 ? 2 : 1); way++) {          // current goes both ways
                int from = way ? b : a, to = way ? a : b;
                if (!pass) supply.first[from]++;
                else { int at = --supply.first[from]; supply.to[at] = to; supply.what[at] = what; }
            }
        }
        if (!pass) {
            for (int n = 1; n < count; n++) supply.first[n] += supply.first[n - 1];
            supply.first[count] = count ? supply.first[count - 1] : 0;
        }
    }
    supplyStart();
    supplyWalk(1 << 30);
    // what the walk cannot account for on a whole base is left alone, rather than cut off wrongly
    for (int n = 0; n < count; n++) supply.flags[n] &= ~((NEED_POWER | NEED_ITEM | NEED_LIQUID) & ~supply.has[n]);
}

// Walks the links again when something has fallen, a few buildings a frame, and every half
// second empties the magazines of what is cut off.
static void supplyTick(Game *g) {
    if (supply.of != g) return;
    if (supply.walk >= 0) supplyWalk(1200);
    else if (supply.dirty) { supply.dirty = false; supplyStart(); }
    if (--supply.wait > 0) return;
    supply.wait = 30;
    for (int n = 0; n < supply.count; n++) {
        if (!(supply.flags[n] & (NEED_ITEM | NEED_LIQUID))) continue;
        if (!(supply.flags[n] & (NEED_ITEM | NEED_LIQUID) & ~supply.has[n])) supply.stock[n] = AMMO_LASTS;
        else if (supply.stock[n]) supply.stock[n]--;
    }
}

// 0 while enemy building i works, else what it lacks: 1 current, 2 ammunition or materials.
int gameFoeStarved(const Game *g, int i) {
    if (supply.of != g || fileOf[i] >= supply.count) return 0;
    int n = fileOf[i], lacks = supply.flags[n] & ~supply.has[n] & (NEED_POWER | NEED_ITEM | NEED_LIQUID);
    return lacks & NEED_POWER ? 1 : lacks && !supply.stock[n] ? 2 : 0;
}

static void supplyFell(int i, int last) {                  // building i goes, the last one takes its place
    if (fileOf[i] < supply.count) { supply.alive[fileOf[i]] = 0; supply.dirty = true; }
    fileOf[i] = fileOf[last];
}
