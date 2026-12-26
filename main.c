/* FARM - невелика ферма для PSP. */
#include <stdio.h>
#include <string.h>
#ifndef PC
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspaudio.h>
PSP_MODULE_INFO("FARM", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
#else
#endif
#include <stdlib.h>

#define RGB(r,g,b) (0xFF000000u | ((b)<<16) | ((g)<<8) | (r))
#define TS 16
#define MW 30
#define MH 17
#define MAGIC 0x46415250
enum { GRASS, SOIL, WET, WATER, HOUSE, SHOP, TREE, WALL, BED, TABLE, BENCH, XTREE, FLOOR, MAT, PATH };
enum { NONE, HOE, CAN, SEED, HAND, ROD, FRUIT, FISH };
#define held() (g.inv[g.tool])
enum { K_USE = 1, K_PREV = 2, K_NEXT = 4, K_INV = 8, K_BACK = 16, K_UP = 32, K_DOWN = 64, K_SAVE = 128, K_LEFT = 256, K_RIGHT = 512, K_MENU = 1024 };
enum { PLAY, INVENTORY, STORE, MENU, SETTINGS };
enum { FARM, HOME, TOWN };
static volatile int snd_f, snd_n, snd_mute;
static void beep(int f, int n) { snd_f = f; snd_n = n; }

typedef struct {
    int magic, day, money, seeds, energy, x, y, tool, fruit, fish;
    int scene, winter, mute;
    unsigned char inv[36]; /* slots 0..8 = hotbar */
    unsigned char map[MH][MW], crop[MH][MW]; /* crop: 0 none, 1..4 growth */
} Game;

/* not saved */
static int cur, picked = -1, screen_id, sel, tick, walk, swing, fishing, fish_t, moving;
static unsigned int rnd = 12345;

static Game g;
static unsigned char other[MH][MW], (*map)[MW];
static unsigned int world[512 * 272];
static int fade, sitting, quit;
static const char *place[3] = { "FARM", "HOME", "TOWN" };
static struct { const char *name, *line[3]; int x, y, girl; unsigned int shirt, hair; } npc[8] = {
 { "MAX",   { "HI NEIGHBOUR", "I LOVE FISHING IN YOUR POND", "PRESS X AGAIN WHEN THE BITE COMES" }, 144, 150, 0, RGB(50,150,80), RGB(90,56,30) },
 { "IVAN",  { "GOOD TO SEE YOU", "THE SHOP HAS FRESH SEEDS", "WATER THEM AND THEN GO TO SLEEP" }, 330, 176, 0, RGB(200,120,40), RGB(30,30,30) },
 { "OLYA",  { "OH HELLO", "YOU LOOK TIRED", "SIT ON A BENCH AND REST FOR A WHILE" }, 190, 190, 1, RGB(220,80,140), RGB(232,190,80) },
 { "KATYA", { "WHAT A NICE DAY", "DO YOU LIKE OUR SQUARE", "IN WINTER WE PUT UP A BIG TREE" }, 300, 112, 1, RGB(140,90,200), RGB(160,60,40) },
 { "PETRO", { "I WORK ALL DAY", "A FRIED FISH GIVES ME ENERGY", "TRY EATING ONE FROM YOUR HOTBAR" }, 100, 118, 0, RGB(180,60,50), RGB(120,120,130) },
 { "TARAS", { "HEY FARMER", "RIPE FRUIT SELLS FOR 30 GOLD", "PICK IT WITH YOUR HAND" }, 384, 112, 0, RGB(60,130,170), RGB(200,130,50) },
 { "SOFIA", { "HI THERE", "I LIKE THE LAMPS AT THE SQUARE", "COME BACK TOMORROW" }, 96, 200, 1, RGB(60,170,160), RGB(60,36,28) },
 { "MARTA", { "WELCOME TO TOWN", "THE ROAD ON THE LEFT LEADS HOME", "HAVE A GOOD HARVEST" }, 392, 190, 1, RGB(230,190,60), RGB(120,60,30) } };
static int talk = -1, page, shown, popup;

static unsigned int *fb;
static int dirx = 0, diry = 1;
static char msg[48];
static int msgt;

static void say(const char *s) { snprintf(msg, sizeof msg, "%s", s); msgt = 120; }

static unsigned int dark(unsigned int c) { return 0xFF000000u | ((c >> 1) & 0x7F7F7F); }

static void rect(int x, int y, int w, int h, unsigned int c) {
    int x2 = x + w > 480 ? 480 : x + w, y2 = y + h > 272 ? 272 : y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    for (int j = y; j < y2; j++)
        for (int i = x; i < x2; i++) fb[j * 512 + i] = c;
}

static void disc(int cx, int cy, int r, unsigned int c) {
    for (int j = -r; j <= r; j++) {
        int i = r;
        while (i * i + j * j > r * r + r) i--;
        rect(cx - i, cy + j, i * 2 + 1, 1, c);
    }
}

/* 3x5 font: one octal digit per row */
static const unsigned short AZ[26] = {
 025755,065656,034443,065556,074647,074644,034553,055755,072227,011152,055655,044447,057755,
 065555,025552,065644,025563,065655,034216,072222,055557,055552,055775,055255,055222,071247};
static const unsigned short NUM[10] = {
 075557,026227,071747,071717,055711,074717,074757,071111,075757,075717};

static void text(int x, int y, const char *s, unsigned int c) {
    for (; *s; s++, x += 8) {
        unsigned short bits = 0;
        if (*s >= 'A' && *s <= 'Z') bits = AZ[*s - 'A'];
        else if (*s >= '0' && *s <= '9') bits = NUM[*s - '0'];
        for (int r = 0; r < 5; r++)
            for (int k = 0; k < 3; k++)
                if (bits & (1 << ((4 - r) * 3 + 2 - k))) rect(x + k * 2, y + r * 2, 2, 2, c);
    }
}

static void enter(int sc, int px, int py) {
    g.scene = sc; g.x = px; g.y = py; fade = 45; sitting = fishing = 0;
    map = sc == FARM ? g.map : other;
    if (sc == HOME) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++)
            other[y][x] = (x < 9 || x > 20 || y < 4 || y > 12) ? WALL : FLOOR;
        other[5][10] = other[6][10] = BED;
        other[8][16] = other[8][17] = TABLE;
        other[12][14] = other[12][15] = MAT;
    } else if (sc == TOWN) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
            other[y][x] = (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) ? TREE : GRASS;
            if (y == 7 || y == 8 || (x > 8 && x < 21 && y > 5 && y < 13)) other[y][x] = PATH;
        }
        for (int y = 1; y < 5; y++) {
            for (int x = 5; x < 9; x++) other[y][x] = SHOP;
            for (int x = 21; x < 25; x++) other[y][x] = HOUSE;
        }
        other[11][11] = other[11][12] = other[11][17] = other[11][18] = BENCH;
        other[8][14] = other[8][15] = other[9][14] = other[9][15] = XTREE;
    }
}

static void new_game(void) {
    memset(&g, 0, sizeof g);
    g.magic = MAGIC; g.day = 1; g.money = 50; g.seeds = 10; g.energy = 100;
    map = g.map; g.scene = FARM; g.x = 4 * TS; g.y = 5 * TS;
    for (int i = 0; i < 7; i++) g.inv[i] = i + 1;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) g.map[y][x] = TREE;
    for (int y = 1; y < 5; y++) for (int x = 2; x < 6; x++) g.map[y][x] = HOUSE;
    static const int pond[6][2] = { {22,25}, {20,27}, {19,26}, {20,28}, {21,27}, {23,25} };
    for (int y = 0; y < 6; y++) for (int x = pond[y][0]; x <= pond[y][1]; x++) g.map[y + 8][x] = WATER;
    g.map[7][MW - 1] = g.map[8][MW - 1] = PATH;
}

static void save_game(void) {
    FILE *f = fopen("farm.sav", "wb");
    if (!f) { say("SAVE ERROR"); return; }
    int ok = fwrite(&g, sizeof g, 1, f) == 1;
    if (fclose(f) != 0) ok = 0;
    say(ok ? "GAME SAVED" : "SAVE ERROR");
}

static void load_game(void) {
    Game t;
    FILE *f = fopen("farm.sav", "rb");
    if (!f) return;
    if (fread(&t, sizeof t, 1, f) == 1 && t.magic == MAGIC) g = t;
    fclose(f);
}

static void sleep_day(void) {
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (g.map[y][x] == WET) {
                if (g.crop[y][x] && g.crop[y][x] < 4) g.crop[y][x]++;
                g.map[y][x] = SOIL;
            }
    g.day++; g.energy = 100;
    say("NEW DAY");
}

/* tile in front of the player */
static void target(int *tx, int *ty) {
    *tx = (g.x + 8) / TS + dirx;
    *ty = (g.y + 12) / TS + diry;
}

static void action(void) {
    int x, y; target(&x, &y);
    if (x < 0 || y < 0 || x >= MW || y >= MH) return;
    if (g.scene == TOWN)
        for (int i = 0; i < 8; i++)
            if (abs(npc[i].x - g.x) < 26 && abs(npc[i].y - g.y) < 26) {
                talk = i; page = shown = 0; msgt = 0; beep(520, 12); return;
            }
    unsigned char *t = &map[y][x];
    if (*t == HOUSE && g.scene == FARM) { beep(300, 10); enter(HOME, 14 * TS + 8, 10 * TS); return; }
    if (*t == BED) { sleep_day(); fade = 60; beep(392, 30); return; }
    if (*t == BENCH) { sitting = 1; g.x = x * TS; g.y = y * TS - 6; dirx = 0; diry = 1; say("RESTING"); return; }
    if (*t == SHOP) { screen_id = STORE; sel = 0; return; }
    if (held() == FISH && g.fish) {
        if (g.energy >= 100) { say("NOT HUNGRY"); return; }
        g.fish--; g.energy = g.energy > 75 ? 100 : g.energy + 25;
        say("ATE A FISH  PLUS 25 ENERGY"); beep(440, 15); swing = 20; return;
    }
    if (g.scene != FARM) return;
    unsigned char *c = &g.crop[y][x];
    if (held() == HAND) {
        if (*c == 4) { *c = 0; g.fruit++; swing = 12; say("FRUIT IN BAG"); }
        return;
    }
    if (held() == NONE || held() >= FRUIT) return;
    if (g.energy < 2) { say("TOO TIRED  GO SLEEP"); return; }
    if (held() == HOE && *t == GRASS) *t = SOIL;
    else if (held() == CAN && *t == SOIL) *t = WET;
    else if (held() == SEED && (*t == SOIL || *t == WET) && !*c) {
        if (!g.seeds) { say("NO SEEDS"); return; }
        g.seeds--; *c = 1; g.money += 15; say("PLANTED  PLUS 15");
    } else if (held() == ROD && *t == WATER) {
        rnd = rnd * 1103515245u + 12345u + tick;
        fishing = 1; fish_t = 60 + (rnd >> 16) % 150;
        say("WAIT FOR THE BITE");
    } else return;
    swing = 20; beep(held() == CAN ? 900 : 180, 8);
    g.energy -= 2;
}

static void store_pick(void) {
    if (sel == 0 || sel == 1) {
        int n = sel ? 5 : 1;
        if (g.money >= 10 * n) { g.money -= 10 * n; g.seeds += n; say("SEEDS BOUGHT"); }
        else say("NO MONEY");
    } else if (sel == 2) {
        if (g.fruit) { g.money += 30 * g.fruit; g.fruit = 0; say("FRUIT SOLD"); }
        else say("NO FRUIT");
    } else if (sel == 3) {
        if (g.fish) { g.money += 20 * g.fish; g.fish = 0; say("FISH SOLD"); }
        else say("NO FISH");
    } else screen_id = PLAY;
}

static int solid(int px, int py) {
    if (px < 0 || py < 0 || px >= MW * TS || py >= MH * TS) return 1;
    int t = map[py / TS][px / TS];
    return t >= WATER && t < FLOOR;
}

static void move(int dx, int dy) {
    if (!dx && !dy) return;
    dirx = dx; diry = dx ? 0 : dy;
    int nx = g.x + dx * 2, ny = g.y + dy * 2;
    /* feet hitbox */
    if (!solid(nx + 3, g.y + 10) && !solid(nx + 12, g.y + 10) && !solid(nx + 3, g.y + 15) && !solid(nx + 12, g.y + 15)) g.x = nx;
    if (!solid(g.x + 3, ny + 10) && !solid(g.x + 12, ny + 10) && !solid(g.x + 3, ny + 15) && !solid(g.x + 12, ny + 15)) g.y = ny;
}

static void update(int hit, int dx, int dy) {
    tick++;
    if (swing) swing--;
    moving = 0;
    if (fade) { fade--; return; }
    if (screen_id == MENU || screen_id == SETTINGS) {
        int n = screen_id == MENU ? 4 : 3;
        if (hit & K_UP) { sel = (sel + n - 1) % n; beep(600, 4); }
        if (hit & K_DOWN) { sel = (sel + 1) % n; beep(600, 4); }
        if (screen_id == SETTINGS) {
            if ((hit & K_USE) && sel == 0) g.winter ^= 1;
            if ((hit & K_USE) && sel == 1) g.mute ^= 1;
            if (((hit & K_USE) && sel == 2) || (hit & K_BACK)) { screen_id = MENU; sel = 2; }
        } else if (hit & K_USE) {
            if (sel == 0) { screen_id = PLAY; fade = 30; }
            if (sel == 1) { int w = g.winter, m = g.mute; new_game(); g.winter = w; g.mute = m; screen_id = PLAY; fade = 30; }
            if (sel == 2) { screen_id = SETTINGS; sel = 0; }
            if (sel == 3) quit = 1;
        }
        snd_mute = g.mute;
        return;
    }
    if (g.scene == TOWN)
        for (int i = 0; i < 8; i++) if (abs(npc[i].x - g.x) > 30 || abs(npc[i].y - g.y) > 30) if (tick % 3 == 0)
            npc[i].x += ((tick / 90 + i) & 3) == 0 ? 1 : ((tick / 90 + i) & 3) == 2 ? -1 : 0;
    if (talk >= 0) {
        int len = strlen(npc[talk].line[page]);
        if (shown < len) { shown++; if (shown % 3 == 0) beep(700, 1); }
        if (hit & K_USE) {
            if (shown < len) shown = len;
            else { shown = 0; if (++page == 3) talk = -1; }
        }
        if (hit & K_BACK) talk = -1;
        return;
    }
    if (screen_id == STORE) {
        if (hit & K_UP) sel = (sel + 4) % 5;
        if (hit & K_DOWN) sel = (sel + 1) % 5;
        if (hit & K_USE) store_pick();
        if (hit & K_BACK) screen_id = PLAY;
        return;
    }
    if (screen_id == INVENTORY) {
        if (hit & K_LEFT) cur = cur / 9 * 9 + (cur + 8) % 9;
        if (hit & K_RIGHT) cur = cur / 9 * 9 + (cur + 1) % 9;
        if (hit & K_UP) cur = (cur + 27) % 36;
        if (hit & K_DOWN) cur = (cur + 9) % 36;
        if (hit & K_USE) {
            if (picked < 0) { if (g.inv[cur]) picked = cur; }
            else { unsigned char t = g.inv[cur]; g.inv[cur] = g.inv[picked]; g.inv[picked] = t; picked = -1; }
        }
        if (hit & (K_INV | K_BACK)) { screen_id = PLAY; picked = -1; }
        return;
    }
    if (fishing) {
        fish_t--;
        if (hit & K_USE) {
            if (fishing == 2) { g.fish++; say("YOU CAUGHT A FISH"); }
            else say("TOO EARLY");
            fishing = 0;
        } else if (hit & K_BACK) fishing = 0;
        else if (fish_t <= 0) {
            if (fishing == 1) { fishing = 2; fish_t = 45; say("BITE  PRESS X"); }
            else { fishing = 0; say("IT GOT AWAY"); }
        }
        return;
    }
    if (sitting) {
        if (dx || dy) { sitting = 0; g.y += 18; }
        else { if (tick % 20 == 0 && g.energy < 100) g.energy++; return; }
    }
    moving = dx || dy;
    move(dx, dy);
    if (moving && ++walk % 14 == 0) beep(90, 2);
    if (g.scene == FARM && g.x > 29 * TS - 14) { enter(TOWN, TS + 4, g.y); return; }
    if (g.scene == TOWN && g.x < 4) { enter(FARM, 28 * TS - 12, g.y); return; }
    if (g.scene == HOME && g.y > 11 * TS - 4 && g.x > 13 * TS && g.x < 16 * TS) { enter(FARM, 4 * TS, 5 * TS); return; }
    if (hit & K_PREV) { g.tool = (g.tool + 8) % 9; popup = 80; beep(500, 2); }
    if (hit & K_NEXT) { g.tool = (g.tool + 1) % 9; popup = 80; beep(560, 2); }
    if (hit & K_INV) { screen_id = INVENTORY; cur = g.tool; return; }
    if (hit & K_USE) action();
    if (hit & K_SAVE) { save_game(); beep(800, 10); }
    if (hit & K_MENU) { save_game(); screen_id = MENU; sel = 0; }
}

static void draw_tile(int x, int y) {
    int px = x * TS, py = y * TS, t = map[y][x], c = g.scene == FARM ? g.crop[y][x] : 0, wn = g.winter;
    if (g.scene == HOME) {
        if (t == WALL) { rect(px, py, TS, TS, y < 4 ? RGB(150, 96, 74) : RGB(34, 24, 22)); if (y < 4) rect(px + 7, py, 2, TS, RGB(172, 116, 90)); return; }
        for (int j = 0; j < 16; j += 8) {
            int row = (py + j) / 8, off = row * 13 % 32;
            for (int i = 0; i < 16; i++) {
                int plank = (px + i + off) / 32, m = (plank * 7 + row * 5) % 4;
                rect(px + i, py + j, 1, 8, RGB(168 + m * 10, 112 + m * 8, 66 + m * 5));
                if ((px + i + off) % 32 == 0) rect(px + i, py + j, 1, 8, RGB(104, 66, 40));
                if ((px + i + off) % 32 == 3) rect(px + i, py + j + 3, 1, 2, RGB(96, 66, 50));
            }
            rect(px, py + j, 16, 1, RGB(212, 158, 100)); rect(px, py + j + 7, 16, 1, RGB(116, 76, 46));
            rect(px + (x * 5 + j) % 9, py + j + 3 + (x & 1), 6, 1, RGB(150, 98, 58));
        }
        if (t == MAT) rect(px, py + 3, TS, 11, RGB(170, 60, 60));
        return;
    }
    if (t == BENCH) { rect(px, py + 3, TS, 4, RGB(150, 96, 50)); rect(px, py + 9, TS, 4, RGB(176, 116, 62)); rect(px + 2, py + 13, 2, 3, RGB(60, 40, 30)); }
    if (t == SOIL || t == WET) {
        rect(px + 1, py + 1, 14, 14, t == WET ? RGB(96, 62, 46) : RGB(168, 116, 70));
        for (int i = 3; i < 14; i += 4) {
            rect(px + 2, py + i, 12, 1, t == WET ? RGB(62, 40, 32) : RGB(122, 80, 50));
            rect(px + 2, py + i + 1, 12, 1, t == WET ? RGB(120, 84, 66) : RGB(196, 144, 92));
        }
    }
    if (c) {
        int sw = (tick / 20 + x) & 1;
        rect(px + 7, py + 13 - c * 2, 2, c * 2, RGB(40, 150, 50));
        rect(px + 4 + sw, py + 12 - c, 3, 2, RGB(80, 204, 70));
        rect(px + 9 + sw, py + 11 - c, 3, 2, RGB(80, 204, 70));
        if (c == 4) { disc(px + 8 + sw, py + 4, 4, RGB(228, 80, 36)); rect(px + 6 + sw, py + 2, 2, 2, RGB(255, 180, 110)); }
    }
}

static unsigned int hsh(int x, int y);

static void tree(int px, int py, int k) {
    int sw = ((tick / 30 + k) & 3) == 0, wn = g.winter, pine = k % 3 == 0;
    unsigned int c0 = wn ? RGB(58,88,104) : RGB(20,66,42), c1 = wn ? RGB(128,166,190) : RGB(38,110,54),
                 c2 = wn ? RGB(216,232,248) : RGB(76,158,58), c3 = wn ? RGB(255,255,255) : RGB(164,218,84);
    rect(px + 5, py + 6, 6, 10, RGB(58,36,28)); rect(px + 6, py + 6, 3, 9, RGB(136,90,52)); rect(px + 4, py + 14, 8, 2, RGB(58,36,28));
    if (pine) {
        for (int l = 0; l < 3; l++)
            for (int j = 0; j < 9; j++) {
                int w = 2 + j + l, y = py - 12 + l * 6 + j, x = px + 8 + (l == 0 ? sw : 0);
                rect(x - w, y, w * 2 + 1, 1, j == 8 ? c0 : c1);
                rect(x - w, y, 1, 1, c0); rect(x + w, y, 1, 1, c0);
                if (j > 1 && j < 7) rect(x - w + 2, y, 2, 1, c2);
            }
        rect(px + 7 + sw, py - 13, 2, 2, c3);
    } else {
        disc(px + 8 + sw, py + 1, 10, c0);
        disc(px + 7 + sw, py, 8, c1);
        disc(px + 4 + sw, py - 3, 4, c2); disc(px + 11 + sw, py - 1, 4, c2); disc(px + 8 + sw, py + 4, 3, c2);
        for (int i = 0; i < 16; i++) {
            int dx = (int)(hsh(k + i, 7) % 15) - 7, dy = (int)(hsh(k + i, 9) % 13) - 6;
            rect(px + 8 + sw + dx, py + dy, 2, 1, i < 6 ? c3 : c0);
        }
        if (!wn && k % 7 == 1) for (int i = 0; i < 3; i++) disc(px + 4 + i * 4 + sw, py + (i & 1) * 5 - 1, 1, RGB(232,70,60));
    }
}

static unsigned int ground[512 * 272];
static int baked = -1;

static unsigned int hsh(int x, int y) { unsigned int n = (unsigned)x * 374761393u + (unsigned)y * 668265263u; n = (n ^ (n >> 13)) * 1274126177u; return n ^ (n >> 16); }

static int noise(int x, int y, int s) {
    int ix = x / s, iy = y / s, fx = x % s * 256 / s, fy = y % s * 256 / s;
    int a = hsh(ix, iy) & 255, b = hsh(ix + 1, iy) & 255, c = hsh(ix, iy + 1) & 255, d = hsh(ix + 1, iy + 1) & 255;
    int t = a + (b - a) * fx / 256, u = c + (d - c) * fx / 256;
    return t + (u - t) * fy / 256;
}

/* grass, dirt paths and cobblestones, drawn once per scene and season */
static void bake(void) {
    static const unsigned int green[4] = { RGB(72,142,62), RGB(88,160,68), RGB(104,176,72), RGB(126,192,78) };
    static const unsigned int snow[4] = { RGB(208,222,242), RGB(222,234,248), RGB(234,242,252), RGB(248,251,255) };
    static const unsigned int dirt[3] = { RGB(176,130,80), RGB(194,150,96), RGB(212,172,114) };
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++) {
            int n = (noise(x, y, 37) * 2 + noise(x, y, 11) + (int)(hsh(x, y) & 63)) / 4;
            int k = n < 80 ? 0 : n < 118 ? 1 : n < 160 ? 2 : 3;
            unsigned int c = g.winter ? snow[k] : green[k];
            int w = noise(x, y, 9) / 40 - 3, d = 99;
            if (g.scene == FARM) {
                if (x >= 66 && abs(y - 128 + w) < d) d = abs(y - 128 + w);
                if (y >= 78 && y < 134 && abs(x - 72 + w) < d) d = abs(x - 72 + w);
                if (d < 10) c = d > 7 ? dark(c) + 0x00203040 : dirt[hsh(x / 2, y / 2) % 3];
            } else if (map[y / TS][x / TS] == PATH || map[y / TS][x / TS] == XTREE || map[y / TS][x / TS] == BENCH) {
                int ox = x + (y / 6 & 1) * 4, m = hsh(ox / 8, y / 6) % 3;
                c = g.winter ? RGB(186 + m * 9, 194 + m * 9, 212 + m * 8) : RGB(168 + m * 14, 158 + m * 13, 142 + m * 11);
                if (ox % 8 == 0 || y % 6 == 0) c = g.winter ? RGB(160,170,192) : RGB(120,110,100);
                else if (ox % 8 == 1 || y % 6 == 1) c |= 0x00181818;
            }
            ground[y * 512 + x] = c;
        }
    for (int i = 0; i < 260; i++) {
        int x = hsh(i, 1) % 470, y = hsh(i, 2) % 260;
        if (ground[y * 512 + x] != (g.winter ? snow[2] : green[2])) continue;
        unsigned int *old = fb; fb = ground;
        if (i % 9 == 0 && !g.winter) {
            unsigned int f = i & 1 ? RGB(250,250,250) : i & 2 ? RGB(250,210,60) : RGB(236,110,160);
            rect(x + 1, y, 1, 3, f); rect(x, y + 1, 3, 1, f); rect(x + 1, y + 1, 1, 1, RGB(255,160,30)); rect(x + 1, y + 3, 1, 2, green[0]);
        } else if (i % 13 == 1) { disc(x, y, 2, RGB(132,132,142)); rect(x - 1, y - 1, 2, 1, RGB(200,200,208)); }
        else { unsigned int t = g.winter ? RGB(190,206,232) : RGB(58,122,52); rect(x, y, 1, 4, t); rect(x + 2, y + 1, 1, 3, t); rect(x - 2, y + 2, 1, 2, t); }
        fb = old;
    }
}

static void shade(int cx, int cy, int rx, int ry) {
    for (int y = cy - ry; y <= cy + ry; y++)
        for (int x = cx - rx; x <= cx + rx; x++)
            if (x >= 0 && y >= 0 && x < 480 && y < 272 && (x - cx) * (x - cx) * ry * ry + (y - cy) * (y - cy) * rx * rx <= rx * rx * ry * ry)
                fb[y * 512 + x] = 0xFF000000u | (((fb[y * 512 + x] >> 2) & 0x3F3F3F) * 3);
}

static void window(int x, int y) {
    rect(x, y, 14, 15, RGB(56, 34, 30)); rect(x + 1, y + 1, 12, 13, RGB(246, 238, 216));
    rect(x + 3, y + 3, 8, 9, RGB(118, 190, 232)); rect(x + 4, y + 4, 2, 4, RGB(226, 246, 255));
    rect(x + 6, y + 3, 2, 9, RGB(246, 238, 216)); rect(x + 3, y + 7, 8, 1, RGB(246, 238, 216));
    rect(x - 1, y + 14, 16, 3, RGB(120, 72, 40));
    for (int k = 0; k < 3; k++) rect(x + 1 + k * 5, y + 13, 2, 2, k & 1 ? RGB(250, 220, 80) : RGB(232, 90, 110));
}

static void building(int px, int shop) {
    unsigned int roof = shop ? RGB(62, 108, 176) : RGB(180, 64, 54), wall = shop ? RGB(236, 210, 158) : RGB(232, 190, 134);
    shade(px + 38, 80, 40, 5);
    rect(px - 1, 24, 66, 57, RGB(56, 34, 30));
    rect(px, 25, 64, 55, wall);
    for (int y = 30; y < 76; y += 5) rect(px, y, 64, 1, dark(wall) + 0x00606060);
    rect(px, 25, 3, 55, RGB(142, 92, 56)); rect(px + 61, 25, 3, 55, RGB(142, 92, 56));
    rect(px, 50, 64, 3, RGB(142, 92, 56)); rect(px, 76, 64, 4, RGB(128, 124, 134));
    rect(px - 5, 10, 74, 19, RGB(56, 34, 30)); rect(px - 4, 11, 72, 17, roof);
    for (int y = 15; y < 27; y += 4) {
        rect(px - 4, y, 72, 1, dark(roof));
        for (int i = (y & 4); i < 70; i += 8) rect(px - 3 + i, y - 3, 1, 3, dark(roof));
    }
    rect(px - 4, 11, 72, 2, roof | 0x00404040);
    window(px + 7, 32); window(px + 43, 32); window(px + 6, 57); window(px + 44, 57);
    rect(px + 24, 56, 16, 24, RGB(56, 34, 30)); rect(px + 26, 58, 12, 22, RGB(140, 86, 48));
    rect(px + 28, 61, 8, 7, RGB(108, 64, 38)); rect(px + 28, 70, 8, 8, RGB(108, 64, 38)); rect(px + 35, 69, 2, 2, RGB(250, 210, 80));
    if (g.winter) { rect(px - 5, 9, 74, 4, RGB(244, 248, 255)); rect(px - 5, 27, 74, 2, RGB(244, 248, 255)); }
    if (shop) {
        for (int i = 0; i < 64; i += 8) { rect(px + i, 49, 8, 6, (i & 8) ? RGB(245, 245, 235) : RGB(220, 70, 60)); rect(px + i + 1, 55, 6, 2, (i & 8) ? RGB(245, 245, 235) : RGB(220, 70, 60)); }
        rect(px + 13, 14, 38, 14, RGB(90, 56, 34)); text(px + 17, 16, "SHOP", RGB(255, 225, 120));
    } else {
        rect(px + 48, 2, 10, 14, RGB(56, 34, 30)); rect(px + 49, 3, 8, 13, RGB(150, 100, 90));
        for (int i = 0; i < 3; i++) { int a = (tick / 2 + i * 10) % 30; disc(px + 53 + a / 5, 2 - a / 3, 1 + a / 12, RGB(226, 226, 232)); }
    }
}

/* o outline, h hair, l hair light, s skin, k blush, e eye, c shirt, d shirt shade, w collar, p pants, b boots */
/* o outline, h hair, l light, s skin, k blush, w white, i iris, e eye, m mouth, c shirt, d shade */
static const char *body[3][15] = {
 { "....oooooo....", "..oohhllhhoo..", ".ohhllllhhhho.", ".ohhlhhhhhhho.", "ohhhhsshhhhhho", "ohhsssssssshho", "ohsweissiewsho", ".osiiissiiiso.", ".okksssssskko.", "..osssmmssso..", "...oooooooo...", "..oocwwwwcoo..", ".ocdccccccdco.", ".ossdccccdsso.", "..oodddddddo.." },
 { "....oooooo....", "..oohhllhhoo..", ".ohhllllhhhho.", ".ohhlhhhhhhho.", "ohhhhhhhhhhhho", "ohhhhhhhhhhhho", "ohhhhhhhhhhhho", ".ohhhhhhhhhho.", ".ohhhhhhhhhho.", "..ohhhhhhhho..", "...oooooooo...", "..oocccccccoo.", ".ocdccccccdco.", ".ossdccccdsso.", "..oodddddddo.." },
 { "....oooooo....", "..oohhllhhoo..", ".ohhllllhhhho.", ".ohhhlhhhhhho.", "ohhhhhhhhsshho", "ohhhhhsssssso.", "ohhhhssssweso.", ".ohhsssssiiso.", ".ohssssssskko.", "..osssssssmo..", "...oooooooo...", ".....cwwc.....", "....ocddco....", "....ocssdo....", ".....ddddo...." } };

static unsigned int colour(char ch, unsigned int shirt, unsigned int hair) {
    switch (ch) {
    case 'o': return RGB(48, 30, 36);
    case 'h': return hair;
    case 'l': return hair | 0x00404040;
    case 's': return RGB(248, 204, 164);
    case 'k': return RGB(240, 140, 128);
    case 'e': return RGB(44, 34, 60);
    case 'i': return RGB(58, 84, 156);
    case 'm': return RGB(186, 86, 86);
    case 'c': return shirt;
    case 'd': return dark(shirt);
    case 'w': return RGB(250, 248, 240);
    }
    return 0;
}

static void person(int x, int y, unsigned int shirt, unsigned int hair, int girl, int step, int fx, int fy) {
    int view = fy < 0 ? 1 : fx ? 2 : 0, flip = fx < 0;
    int top = y - 5 - (step >= 0 && (step & 1)) - (step < 0 && (tick / 30 & 1));
    disc(x + 8, y + 16, 4, g.scene == HOME ? RGB(150, 104, 66) : g.winter ? RGB(188, 204, 228) : RGB(70, 138, 58));
    for (int r = 0; r < 15; r++)
        for (int i = 0; i < 14; i++) {
            char ch = body[view][r][i];
            if (tick % 150 < 6 && r == 6 && (ch == 'w' || ch == 'e' || ch == 'i')) ch = 's';
            if (tick % 150 < 6 && r == 7 && ch == 'i') ch = 'o';
            unsigned int col = colour(ch, shirt, hair);
            if (col) rect(x + 1 + (flip ? 13 - i : i), top + r, 1, 1, col);
        }
    if (girl) {
        if (view != 2 || !flip) { rect(x + 2, top + 4, 2, 9, hair); rect(x + 1, top + 6, 1, 6, dark(hair)); }
        if (view != 2 || flip) { rect(x + 12, top + 4, 2, 9, hair); rect(x + 14, top + 6, 1, 6, dark(hair)); }
    }
    unsigned int ink = RGB(48, 30, 36), jeans = RGB(72, 104, 172), skin = RGB(248, 204, 164), shoe = RGB(132, 80, 46);
    int side = view == 2, lx = x + (side ? 6 : 5), w = side ? 4 : 6, ly = top + 15;
    /* one solid block for both legs, so they can never drift apart; only the feet step */
    if (!girl) {
        rect(lx - 1, ly, w + 2, 7, ink);
        rect(lx, ly, w, 6, jeans);
        rect(lx, ly, w, 1, RGB(110, 70, 40));
        if (!side) { rect(lx + w / 2 - 1, ly + 3, 2, 3, dark(jeans)); rect(lx + 1, ly + 1, 1, 5, RGB(110, 144, 206)); }
        else rect(lx + 1, ly + 1, 1, 5, RGB(110, 144, 206));
        ly += 6;
    } else {
        /* legs first, from the waist down, then the skirt over them: no gap possible */
        rect(lx, top + 14, w, 8, ink); rect(lx + 1, top + 14, w - 2, 7, skin);
        rect(x + 3, top + 14, 10, 5, ink); rect(x + 4, top + 14, 8, 4, shirt);
        rect(x + 2, top + 17, 12, 3, ink); rect(x + 3, top + 17, 10, 2, dark(shirt));
        ly += 6;
    }
    int left = step == 0, right = step == 2;
    if (side) {
        int fx0 = flip ? lx - 2 : lx - 1;
        rect(fx0, ly, w + 3, 3, ink); rect(fx0 + 1, ly, w + 1, 2 - (left || right), shoe);
    } else {
        rect(lx - 1, ly - left, w / 2 + 1, 3, ink); rect(lx, ly - left, w / 2, 2, shoe);
        rect(lx + w / 2, ly - right, w / 2 + 1, 3, ink); rect(lx + w / 2, ly - right, w / 2, 2, shoe);
    }
    if (step >= 0) { /* swinging hands */
        int a = step == 0 ? 1 : step == 2 ? -1 : 0;
        if (side) { rect(x + 7 + a * (flip ? -1 : 1), top + 14, 2, 1, skin); }
        else { rect(x + 2, top + 13 + a, 2, 2, skin); rect(x + 12, top + 13 - a, 2, 2, skin); }
    }
}

static void player(void) {
    person(g.x, g.y, RGB(60, 96, 204), RGB(232, 188, 72), 0, moving ? (walk / 5) & 3 : -1, dirx, diry);
    if (swing) {
        int tx, ty; target(&tx, &ty);
        int cx = tx * TS + 8, cy = ty * TS + 8, hx = g.x + 8 + dirx * 5, hy = g.y + 7;
        if (held() == HOE || held() == ROD) {
            int f = swing > 13 ? 0 : swing > 9 ? 1 : 2, way = dirx < 0 ? -1 : 1;
            int ex = hx + way * (f == 0 ? -7 : f == 1 ? 6 : 11), ey = hy + (f == 0 ? -13 : f == 1 ? -12 : 7);
            for (int i = 0; i <= 14; i++) rect(hx + (ex - hx) * i / 14, hy + (ey - hy) * i / 14, 2, 2, RGB(140, 90, 50));
            rect(ex - 3, ey - 1, 8, 3, RGB(70, 74, 90)); rect(ex - 2, ey - 1, 6, 2, RGB(214, 220, 232));
            if (f == 1) for (int i = 0; i < 8; i++) rect(hx + way * (i + 2), hy - 17 + i * i / 6, 2, 1, RGB(255, 255, 255));
        } else if (held() == CAN) {
            rect(hx - 5, hy - 2, 10, 7, RGB(70, 130, 200)); rect(hx + dirx * 6 - 2, hy - 4, 5, 3, RGB(190, 200, 214));
            for (int i = 0; i < 7; i++) rect(cx - 7 + i * 2, hy + (tick * 2 + i * 5) % 14, 2, 3, RGB(150, 214, 255));
        }
        if (swing < 10) for (int i = 0; i < 6; i++) {
            static const int vx[6] = { -5, -3, -1, 1, 3, 5 };
            int t = 10 - swing;
            rect(cx + vx[i] * t / 2, cy + 3 - t * (3 - (i & 1)) / 2 + t * t / 8, 2, 2, held() == CAN ? RGB(150, 214, 255) : held() == HOE ? RGB(150, 100, 60) : RGB(255, 232, 100));
        }
    }
}

static void glow(int cx, int cy, int r) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            int k = (r * r - x * x - y * y) * 70 / (r * r), px = cx + x, py = cy + y;
            if (k <= 0 || px < 0 || py < 0 || px >= 480 || py >= 272) continue;
            unsigned int c = fb[py * 512 + px];
            int R = (c & 255) + k, G = ((c >> 8) & 255) + k * 3 / 4, B = ((c >> 16) & 255) + k / 4;
            fb[py * 512 + px] = RGB(R > 255 ? 255 : R, G > 255 ? 255 : G, B > 255 ? 255 : B);
        }
}

static void bush(int x, int y, int k) {
    unsigned int a = g.winter ? RGB(150, 180, 200) : RGB(34, 100, 48), b = g.winter ? RGB(242, 248, 255) : RGB(72, 154, 60);
    shade(x + 1, y + 6, 12, 3);
    disc(x - 5, y + 2, 5, a); disc(x + 5, y + 2, 5, a); disc(x, y - 1, 7, a);
    disc(x - 4, y, 3, b); disc(x + 1, y - 3, 4, b); disc(x + 6, y + 1, 2, b);
    if (!g.winter) for (int i = 0; i < 4; i++) rect(x - 7 + (i * 5 + k * 3) % 14, y - 3 + (i * 3 + k) % 8, 2, 2, k & 1 ? RGB(232, 64, 90) : RGB(250, 220, 90));
}

static void scene(void) {
    unsigned int *screen = fb; fb = world;
    if (g.scene != HOME) {
        if (baked != g.scene * 2 + g.winter) { bake(); baked = g.scene * 2 + g.winter; }
        memcpy(world, ground, sizeof world);
    }
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) draw_tile(x, y);
    if (g.scene != HOME) for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (map[y][x] == TREE) shade(x * TS + 11, y * TS + 14, 10, 4);
    if (g.scene != HOME) for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (map[y][x] == TREE) tree(x * TS, y * TS, x + y);
    if (g.scene == FARM) {
        for (int p = 0; p < 2; p++)
            for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++)
                if (map[y][x] == WATER) disc(x * TS + 8, y * TS + 8, p ? 12 : 14, p ? (g.winter ? RGB(150, 200, 236) : RGB(52, 126, 208)) : RGB(214, 190, 130));
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++)
            if (map[y][x] == WATER && map[y - 1][x] == WATER && map[y + 1][x] == WATER && map[y][x - 1] == WATER && map[y][x + 1] == WATER)
                disc(x * TS + 8, y * TS + 8, 11, g.winter ? RGB(128, 180, 228) : RGB(38, 100, 184));
        for (int i = 0; i < 12; i++) {
            int wx = 325 + (i * 37 + (g.winter ? 0 : tick / 4)) % 110, wy = 138 + i * 7;
            if (map[wy / TS][wx / TS] == WATER) rect(wx, wy, 6, 1, RGB(190, 224, 250));
        }
        for (int i = 0; i < 4; i++) {
            static const int lx[4] = { 352, 420, 438, 370 }, ly[4] = { 150, 166, 196, 212 };
            int b = (tick / 25 + i) & 1;
            if (!g.winter) { disc(lx[i], ly[i] + b, 5, RGB(40,128,70)); rect(lx[i], ly[i] + b - 1, 6, 2, RGB(52,126,208)); if (i & 1) disc(lx[i] - 2, ly[i] + b - 1, 2, RGB(248,160,200)); }
            int rx = 318 + i * 9, ry = 176 + (i & 1) * 12 + i * 6, sw = (tick / 18 + i) & 1;
            rect(rx + sw, ry - 12, 1, 12, RGB(70,140,56)); rect(rx + 4, ry - 8, 1, 9, RGB(96,164,60)); rect(rx + sw - 1, ry - 15, 3, 5, RGB(130,82,44));
        }
        for (int i = 0; i < 14; i++) {
            int wx = 312 + i * 41 % 140, wy = 136 + i * 29 % 88;
            if (map[wy / TS][wx / TS] == WATER && (tick / 6 + i * 5) % 24 < 6) { rect(wx - 2, wy, 5, 1, RGB(255, 255, 255)); rect(wx, wy - 2, 1, 5, RGB(255, 255, 255)); }
        }
        building(2 * TS, 0);
        bush(24, 76, 1); bush(105, 76, 2);
    } else if (g.scene == HOME) {
        shade(168, 128, 22, 5);
        rect(146, 68, 40, 16, RGB(66, 40, 28)); rect(148, 70, 36, 13, RGB(150, 96, 54)); rect(152, 73, 28, 7, RGB(124, 76, 42));
        disc(148, 68, 3, RGB(150, 96, 54)); disc(183, 68, 3, RGB(150, 96, 54));
        rect(147, 82, 38, 44, RGB(66, 40, 28)); rect(149, 82, 34, 42, RGB(236, 232, 222));
        rect(153, 85, 26, 11, RGB(176, 188, 210)); rect(154, 85, 24, 9, RGB(255, 255, 255)); rect(158, 88, 16, 1, RGB(214, 222, 238));
        rect(149, 98, 34, 26, RGB(188, 52, 66)); rect(149, 98, 34, 6, RGB(250, 244, 232)); rect(149, 103, 34, 1, RGB(200, 190, 176));
        for (int j = 108; j < 122; j += 9) for (int i = 153; i < 180; i += 9) { rect(i + 1, j, 3, 5, RGB(228, 104, 108)); rect(i, j + 1, 5, 3, RGB(228, 104, 108)); }
        rect(149, 104, 3, 20, RGB(152, 36, 52)); rect(180, 104, 3, 20, RGB(152, 36, 52));
        rect(146, 123, 40, 8, RGB(66, 40, 28)); rect(148, 124, 36, 5, RGB(150, 96, 54));
        rect(256, 128, 32, 14, RGB(160, 104, 56)); rect(260, 142, 3, 6, RGB(90, 56, 34)); rect(281, 142, 3, 6, RGB(90, 56, 34)); disc(272, 131, 3, RGB(228, 80, 36));
        rect(288, 34, 40, 34, RGB(120, 110, 110)); rect(296, 46, 24, 22, RGB(30, 20, 18));
        for (int i = 0; i < 4; i++) disc(300 + i * 5, 64 - (tick / 4 + i * 3) % 7, 3, i & 1 ? RGB(255, 190, 40) : RGB(240, 100, 30));
        rect(190, 20, 30, 26, RGB(90, 56, 34)); rect(193, 23, 24, 20, g.winter ? RGB(200, 220, 245) : RGB(140, 210, 240));
        glow(308, 62, 46); glow(204, 40, 30);
        rect(196, 140, 48, 30, RGB(80, 120, 170)); rect(200, 144, 40, 22, RGB(120, 165, 205));
    } else {
        building(5 * TS, 1);
        building(21 * TS, 0);
        bush(70, 78, 1); bush(154, 78, 0); bush(324, 78, 3); bush(410, 78, 2);
        if (g.winter) {
            rect(236, 146, 8, 12, RGB(110, 72, 42));
            for (int l = 0; l < 4; l++) for (int j = 0; j < 14; j++) rect(240 - j - l * 3, 92 + l * 13 + j, (j + l * 3) * 2 + 1, 1, l & 1 ? RGB(34, 120, 64) : RGB(26, 100, 54));
            static const unsigned int lamp[3] = { RGB(255, 60, 60), RGB(255, 220, 50), RGB(70, 170, 255) };
            for (int i = 0; i < 16; i++) disc(240 + ((i * 13) % 25) - 12, 104 + i * 3, 2, lamp[(i + tick / 15) % 3]);
            disc(240, 90, 4, RGB(255, 236, 80));
        } else {
            disc(240, 144, 17, RGB(150, 150, 165)); disc(240, 144, 13, RGB(60, 140, 220)); rect(238, 130, 4, 14, RGB(170, 170, 180));
            for (int i = 0; i < 6; i++) { int a = (tick + i * 7) % 20; rect(240 + (i - 3) * a / 4, 130 - a + a * a / 16, 2, 2, RGB(190, 230, 255)); }
        }
        for (int i = 0; i < 4; i++) {
            int lx = i & 1 ? 326 : 148, ly = i & 2 ? 208 : 100;
            shade(lx + 2, ly + 1, 7, 2); rect(lx, ly - 26, 3, 27, RGB(56,52,66)); rect(lx - 3, ly - 33, 9, 8, RGB(56,52,66));
            rect(lx - 1, ly - 31, 5, 5, (tick / 20 + i) % 5 ? RGB(255,222,110) : RGB(255,244,180));
        }
        for (int i = 0; i < 4; i++) glow(i & 1 ? 327 : 149, (i & 2 ? 208 : 100) - 29, 17);
        for (int i = 0; i < 8; i++) {
            int d = ((tick / 90 + i) & 3);
            shade(npc[i].x + 8, npc[i].y + 17, 7, 3);
            if (talk == i) { person(npc[i].x, npc[i].y, npc[i].shirt, npc[i].hair, npc[i].girl, -1, 0, 1); continue; }
            person(npc[i].x, npc[i].y, npc[i].shirt, npc[i].hair, npc[i].girl, d & 1 ? -1 : (tick / 9) & 3, d == 0 ? 1 : d == 2 ? -1 : 0, 1);
        }
    }
    if (!g.winter && g.scene != HOME) for (int i = 0; i < 5; i++) {
        int bx = (i * 97 + tick / 2) % 470, by = 60 + i * 33 + ((tick / 10 + i) & 3) * 2, w = 1 + ((tick / 6 + i) & 1) * 2;
        rect(bx - w, by, w, 3, RGB(255, 170, 60)); rect(bx + 1, by, w, 3, RGB(255, 170, 60)); rect(bx, by, 1, 3, RGB(40, 30, 30));
    }
    player();
    if (g.scene != HOME) for (int i = 0; i < 9; i++) if (!g.winter) {
        int lx = (i * 83 + tick / 2) % 480, ly = (i * 61 + tick / 3) % 272;
        rect(lx, ly + ((tick / 12 + i) & 1), 3, 2, i & 1 ? RGB(250, 180, 200) : RGB(190, 220, 90));
    }
    if (fishing) {
        int tx, ty; target(&tx, &ty);
        int bx = tx * TS + 8, by = ty * TS + 8 + ((tick / (fishing == 2 ? 3 : 20)) & 1) * 2;
        for (int i = 0; i <= 24; i++) rect(g.x + 8 + (bx - g.x - 8) * i / 24, g.y + 6 + (by - g.y - 6) * i / 24, 1, 1, RGB(240, 240, 240));
        disc(bx, by, 3, RGB(230, 60, 50));
        if (fishing == 2) { rect(g.x + 6, g.y - 18, 4, 8, RGB(255, 220, 40)); rect(g.x + 6, g.y - 8, 4, 3, RGB(255, 220, 40)); }
    }
    fb = screen;
    int cx = g.x + 8 - 120, cy = g.y + 8 - 68;
    cx = cx < 0 ? 0 : cx > 240 ? 240 : cx; cy = cy < 0 ? 0 : cy > 136 ? 136 : cy;
    static unsigned char lut[3][256];
    if (!lut[0][255])
        for (int i = 0; i < 256; i++) {
            int v = i + (i - 128) / 8;
            v = v < 0 ? 0 : v > 255 ? 255 : v;
            lut[0][i] = v + (255 - v) / 24; lut[1][i] = v; lut[2][i] = v - v / 24;
        }
    for (int y = 0; y < 272; y += 2) {
        unsigned int *d = fb + y * 512, *src = world + (cy + y / 2) * 512 + cx;
        for (int x = 0; x < 240; x++) {
            unsigned int c = src[x], o = RGB(lut[0][c & 255], lut[1][(c >> 8) & 255], lut[2][(c >> 16) & 255]);
            d[x * 2] = d[x * 2 + 1] = d[x * 2 + 512] = d[x * 2 + 513] = o;
        }
    }
    for (int y = 0; y < 272; y++) {
        int w = y < 136 ? y : 271 - y, edge = w < 30 ? 44 - w : 14;
        for (int x = 0; x < edge; x++) {
            unsigned int *l = fb + y * 512 + x, *r = fb + y * 512 + 479 - x;
            if (x < edge / 2) { *l = dark(*l) + ((dark(*l) >> 1) & 0x7F7F7F); *r = dark(*r) + ((dark(*r) >> 1) & 0x7F7F7F); }
            else if ((x + y) & 1) { *l = dark(*l) + ((dark(*l) >> 1) & 0x7F7F7F); *r = dark(*r) + ((dark(*r) >> 1) & 0x7F7F7F); }
        }
    }
    if (g.winter && g.scene != HOME) for (int i = 0; i < 70; i++)
        rect((i * 71 + tick / 3 + ((tick / 20 + i) & 3)) % 480, (i * 43 + tick * (1 + i % 2) / 2) % 272, 2, 2, RGB(255, 255, 255));
}

static void panel(const char *title) {
    rect(96, 56, 288, 168, RGB(90, 56, 34));
    rect(100, 60, 280, 160, RGB(232, 196, 132));
    text(116, 72, title, RGB(120, 40, 30));
}

static void icon(int x, int y, int it) {
    unsigned int wood = RGB(150, 98, 52), iron = RGB(205, 212, 222);
    int n = it == SEED ? g.seeds : it == FRUIT ? g.fruit : it == FISH ? g.fish : -1;
    if (!it || !n) return;
    if (it == HOE) { for (int i = 0; i < 12; i++) rect(x + 3 + i, y + 16 - i, 2, 2, wood); rect(x + 9, y + 3, 9, 3, iron); rect(x + 16, y + 5, 3, 5, iron); }
    if (it == CAN) { rect(x + 5, y + 8, 9, 9, RGB(90, 150, 210)); rect(x + 7, y + 5, 5, 3, iron); rect(x + 14, y + 9, 4, 2, iron); rect(x + 17, y + 6, 2, 4, iron); rect(x + 2, y + 9, 3, 6, iron); }
    if (it == SEED) { rect(x + 5, y + 4, 11, 13, RGB(214, 180, 120)); rect(x + 5, y + 4, 11, 3, wood); disc(x + 10, y + 12, 3, RGB(70, 170, 60)); }
    if (it == HAND) { rect(x + 6, y + 9, 9, 8, RGB(240, 196, 160)); for (int i = 0; i < 4; i++) rect(x + 6 + i * 3, y + 3 + (i == 0 || i == 3), 2, 7, RGB(240, 196, 160)); rect(x + 3, y + 10, 3, 4, RGB(240, 196, 160)); }
    if (it == ROD) { for (int i = 0; i < 14; i++) rect(x + 3 + i, y + 16 - i, 2, 2, wood); rect(x + 17, y + 4, 1, 10, iron); disc(x + 17, y + 15, 2, RGB(230, 60, 50)); }
    if (it == FRUIT) { disc(x + 10, y + 11, 6, RGB(228, 80, 36)); rect(x + 9, y + 3, 3, 3, RGB(60, 160, 60)); rect(x + 7, y + 8, 2, 2, RGB(255, 180, 110)); }
    if (it == FISH) { disc(x + 9, y + 10, 5, RGB(70, 130, 200)); rect(x + 15, y + 6, 3, 9, RGB(70, 130, 200)); rect(x + 6, y + 8, 2, 2, RGB(255, 255, 255)); }
    if (n >= 0) {
        char s[12];
        snprintf(s, sizeof s, "%d", n);
        int tx = x + 23 - (int)strlen(s) * 8;
        text(tx + 1, y + 12, s, RGB(0, 0, 0));
        text(tx, y + 11, s, RGB(255, 255, 255));
    }
}

static void slot(int x, int y, int i, int marked) {
    if (marked) rect(x - 1, y - 1, 26, 26, RGB(255, 255, 255));
    rect(x + 1, y + 1, 22, 22, RGB(55, 55, 55));
    rect(x + 3, y + 3, 20, 20, RGB(255, 255, 255));
    rect(x + 3, y + 3, 18, 18, i == picked ? RGB(232, 200, 90) : RGB(139, 139, 139));
    icon(x + 2, y + 2, g.inv[i]);
}

static void draw(void) {
    static const char *names[8] = { "", "HOE", "WATER", "SEEDS", "HAND", "ROD", "FRUIT", "FISH" };
    static const char *items[5] = { "BUY 1 SEED    10", "BUY 5 SEEDS   50", "SELL FRUIT    30", "SELL FISH     20", "EXIT" };
    char s[64];
    unsigned int ink = RGB(60, 36, 24);
    if (fade) {
        rect(0, 0, 480, 272, RGB(0, 0, 0));
        text(224, 132, place[g.scene], RGB(255, 255, 255));
        return;
    }
    scene();
    if (screen_id == MENU || screen_id == SETTINGS) {
        static const char *m[4] = { "CONTINUE", "NEW GAME", "SETTINGS", "EXIT" };
        const char *st[3] = { g.winter ? "SEASON  WINTER" : "SEASON  SUMMER", g.mute ? "SOUND   OFF" : "SOUND   ON", "BACK" };
        panel(screen_id == MENU ? "MY LITTLE FARM  V15" : "SETTINGS");
        for (int i = 0; i < (screen_id == MENU ? 4 : 3); i++) {
            if (i == sel) rect(108, 94 + i * 24, 264, 18, RGB(255, 236, 170));
            text(160, 98 + i * 24, screen_id == MENU ? m[i] : st[i], ink);
        }
        return;
    }
    rect(0, 0, 480, 16, RGB(40, 28, 24));
    snprintf(s, sizeof s, "DAY %d  GOLD %d  SEEDS %d  EN %d", g.day, g.money, g.seeds, g.energy);
    text(4, 3, s, RGB(255, 230, 150));
    text(456, 3, "V15", RGB(150, 220, 255));
    text(392, 3, names[held()], RGB(255, 255, 255));
    rect(130, 246, 220, 26, RGB(198, 198, 198));
    for (int k = 0; k < 9; k++) slot(132 + k * 24, 247, k, 0);
    if (screen_id == PLAY) {
        int hx = 132 + g.tool * 24 - 2;
        rect(hx, 245, 28, 3, RGB(255, 255, 255)); rect(hx, 269, 28, 3, RGB(255, 255, 255));
        rect(hx, 245, 3, 27, RGB(255, 255, 255)); rect(hx + 25, 245, 3, 27, RGB(255, 255, 255));
        rect(hx - 1, 244, 30, 1, RGB(20, 20, 20)); rect(hx + 3, 248, 22, 1, RGB(20, 20, 20));
        rect(hx - 1, 244, 1, 28, RGB(20, 20, 20)); rect(hx + 28, 244, 1, 28, RGB(20, 20, 20));
        rect(hx + 3, 248, 1, 21, RGB(20, 20, 20)); rect(hx + 24, 248, 1, 21, RGB(20, 20, 20));
        if (popup > 0 && held()) {
            popup--;
            int wx = 240 - (int)strlen(names[held()]) * 4;
            text(wx + 1, 215, names[held()], RGB(0, 0, 0)); text(wx, 214, names[held()], RGB(255, 255, 255));
        }
    }
    if (screen_id == INVENTORY) {
        rect(124, 70, 232, 150, RGB(30, 30, 30));
        rect(126, 72, 228, 146, RGB(198, 198, 198));
        text(134, 78, "INVENTORY", RGB(60, 60, 60));
        for (int k = 9; k < 36; k++) slot(132 + k % 9 * 24, 92 + (k / 9 - 1) * 24, k, k == cur);
        for (int k = 0; k < 9; k++) slot(132 + k * 24, 170, k, k == cur);
        text(134, 202, "X MOVE     O CLOSE", RGB(60, 60, 60));
    } else if (screen_id == STORE) {
        panel("SEED SHOP");
        for (int i = 0; i < 5; i++) {
            if (i == sel) rect(108, 92 + i * 20, 264, 18, RGB(255, 236, 170));
            text(132, 96 + i * 20, items[i], ink);
        }
        rect(116, 98 + sel * 20, 6, 6, RGB(180, 60, 50));
        text(116, 200, "X BUY OR SELL   O CLOSE", ink);
    }
    if (talk >= 0) {
        rect(20, 172, 440, 96, RGB(70, 40, 26)); rect(24, 176, 432, 88, RGB(214, 160, 90)); rect(28, 180, 424, 80, RGB(248, 222, 164));
        rect(34, 186, 76, 68, RGB(120, 72, 40)); rect(37, 189, 70, 62, RGB(150, 206, 232));
        for (int r = 0; r < 13; r++) for (int i = 0; i < 14; i++) {
            unsigned int col = colour(body[0][r][i], npc[talk].shirt, npc[talk].hair);
            if (col) rect(37 + i * 5, 191 + r * 5, 5, r == 12 ? 0 : 5, col);
        }
        if (npc[talk].girl) { rect(42, 215, 10, 36, npc[talk].hair); rect(92, 215, 10, 36, npc[talk].hair); }
        text(124, 190, npc[talk].name, RGB(150, 50, 36));
        rect(124, 204, 312, 1, RGB(190, 140, 80));
        snprintf(s, sizeof s, "%.*s", shown, npc[talk].line[page]);
        text(124, 216, s, ink);
        text(380, 244, (tick / 20) & 1 ? "X NEXT" : "", ink);
        return;
    }
    if (msgt > 0) { msgt--; rect(0, 228, 480, 16, RGB(40, 28, 24)); text(4, 231, msg, RGB(255, 255, 255)); }
}

#ifndef PC
static int exit_cb(int a, int b, void *c) { sceKernelExitGame(); return 0; }
static int cb_thread(SceSize args, void *argp) {
    int id = sceKernelCreateCallback("exit", exit_cb, NULL);
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}

static int audio_thread(SceSize args, void *argp) {
    static short buf[2][1024];
    static const int tune[16] = { 262, 330, 392, 330, 294, 370, 440, 370, 247, 294, 392, 294, 262, 330, 392, 523 };
    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 512, PSP_AUDIO_FORMAT_STEREO);
    unsigned int p = 0, q = 0, t = 0;
    for (int b = 0; ; b ^= 1) {
        for (int i = 0; i < 512; i++, t++) {
            int v = 0, note = tune[(t / 16000) % 16], env = 16000 - t % 16000;
            p += note * 97391u; q += snd_f * 97391u;
            v = ((p >> 31) ? 1 : -1) * env / 16;
            if (snd_n > 0) v += (q >> 31) ? 3500 : -3500;
            if (snd_mute) v = 0;
            buf[b][i * 2] = buf[b][i * 2 + 1] = v;
        }
        if (snd_n > 0) snd_n--;
        sceAudioOutputBlocking(ch, PSP_AUDIO_VOLUME_MAX, buf[b]);
    }
    return 0;
}

int main(void) {
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    sceDisplaySetMode(0, 480, 272);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    new_game();
    load_game();
    snd_mute = g.mute;
    enter(g.scene, g.x, g.y); fade = 0;
    screen_id = MENU;
    int au = sceKernelCreateThread("audio", audio_thread, 0x12, 0x4000, 0, 0);
    if (au >= 0) sceKernelStartThread(au, 0, 0);
    say("X USE   L R TOOL   TRIANGLE BAG   START SAVE");
    msgt = 360;
    SceCtrlData pad;
    unsigned int old = 0;
    int buf = 0;
    static const unsigned int btn[11] = { PSP_CTRL_CROSS, PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER, PSP_CTRL_TRIANGLE,
        PSP_CTRL_CIRCLE, PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_START, PSP_CTRL_LEFT, PSP_CTRL_RIGHT, PSP_CTRL_SELECT };
    while (!quit) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int b = pad.Buttons, down = b & ~old;
        old = b;
        int hit = 0, dx = 0, dy = 0;
        for (int i = 0; i < 11; i++) if (down & btn[i]) hit |= 1 << i;
        if ((b & PSP_CTRL_LEFT) || pad.Lx < 60) dx = -1;
        if ((b & PSP_CTRL_RIGHT) || pad.Lx > 196) dx = 1;
        if ((b & PSP_CTRL_UP) || pad.Ly < 60) dy = -1;
        if ((b & PSP_CTRL_DOWN) || pad.Ly > 196) dy = 1;
        update(hit, dx, dy);
        /* draw into the hidden buffer, then flip */
        buf ^= 1;
        fb = (unsigned int *)(0x44000000 + buf * 0x88000);
        draw();
        sceDisplaySetFrameBuf(fb, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStart();
    }
    sceKernelExitGame();
    return 0;
}
#else
static void shot(const char *n) {
    draw();
    FILE *f = fopen(n, "wb");
    fprintf(f, "P6 480 272 255\n");
    for (int j = 0; j < 272; j++) for (int i = 0; i < 480; i++) fwrite(&fb[j * 512 + i], 3, 1, f);
    fclose(f);
}
#define CHECK(c) do { if (!(c)) { printf("FAIL %d\n", __LINE__); return 1; } } while (0)
int main(void) {
    static unsigned int screen[512 * 272];
    fb = screen;
    new_game();
    g.x = 10 * TS; g.y = 7 * TS; dirx = 0; diry = 1;
    int x, y; target(&x, &y);
    g.tool = 0; action(); g.tool = 2; action();
    CHECK(g.money == 65 && g.seeds == 9);
    for (int i = 0; i < 3; i++) { g.tool = 1; action(); sleep_day(); }
    for (int i = 0; i < 4; i++) { g.map[9][12 + i] = WET; g.crop[9][12 + i] = i + 1; }
    g.tool = 3; action(); CHECK(g.fruit == 1);
    screen_id = STORE; sel = 2; store_pick(); CHECK(g.money == 95 && !g.fruit);
    sel = 1; store_pick(); CHECK(g.money == 45 && g.seeds == 14);
    shot("shop.ppm");
    screen_id = PLAY;
    g.x = 19 * TS - 1; g.y = 10 * TS - 8; dirx = 1; diry = 0; g.tool = 4;
    update(K_USE, 0, 0); CHECK(fishing == 1);
    while (fishing == 1) update(0, 0, 0);
    shot("game.ppm");
    update(K_USE, 0, 0); CHECK(g.fish == 1 && !fishing);
    update(K_INV, 0, 0); CHECK(cur == 4);
    update(K_USE, 0, 0); update(K_DOWN, 0, 0); update(K_USE, 0, 0); CHECK(g.inv[4] == NONE && g.inv[13] == ROD);
    shot("bag.ppm");
    update(K_USE, 0, 0); update(K_UP, 0, 0); update(K_USE, 0, 0); CHECK(g.inv[4] == ROD);
    update(K_BACK, 0, 0);
    g.tool = 6; g.fish = 1; g.energy = 50; dirx = -1; diry = 0; g.x = 8 * TS; g.y = 8 * TS; action(); CHECK(g.energy == 75 && g.fish == 0);
    enter(TOWN, npc[2].x - 18, npc[2].y); fade = 0; g.tool = 0; action(); CHECK(talk == 2);
    for (int i = 0; i < 60; i++) update(0, 0, 0);
    shot("talk.ppm"); update(K_USE, 0, 0); CHECK(page == 1);
    update(K_BACK, 0, 0); CHECK(talk < 0);
    screen_id = MENU; sel = 0; shot("menu.ppm"); screen_id = PLAY;
    enter(HOME, 14 * TS, 7 * TS); fade = 0; shot("home.ppm");
    g.winter = 1; enter(TOWN, 13 * TS, 9 * TS); fade = 0; tick = 40; shot("town.ppm");
    g.winter = 0; enter(FARM, 7 * TS, 5 * TS); fade = 0; shot("farm.ppm");
    g.x = 29 * TS - 16; g.y = 7 * TS; update(0, 1, 0); update(0, 1, 0); CHECK(g.scene == TOWN);
    for (int i = 0; i < 40000; i++) { rnd = rnd * 75 + 74; update(rnd % 7 ? 0 : (rnd >> 8) & 1023, (int)(rnd % 3) - 1, (int)(rnd / 3 % 3) - 1); if (i % 97 == 0) draw(); }
    save_game(); int m = g.money; g.money = -1; load_game(); CHECK(g.money == m);
    puts("OK");
    return 0;
}
#endif
