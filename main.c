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
PSP_HEAP_SIZE_KB(4096);
#else
#endif
#include <stdlib.h>

#define RGB(r,g,b) (0xFF000000u | ((b)<<16) | ((g)<<8) | (r))
#define TS 16
#define MW 30
#define MH 17
#define MAGIC 0x46415250
enum { GRASS, SOIL, WET, WATER, HOUSE, SHOP, TREE, WALL, BED, TABLE, BENCH, XTREE, BUSH, ROCK, ORE, CAVE, FLOOR, MAT, PATH, FENCE, SPRINK, CHEST, SCARE, SAPL, SAPL2, OAK, SIGN, LADDER }; /* new tiles go at the END: the farm map is saved */
enum { NONE, HOE, CAN, SEED, HAND, ROD, FRUIT, FISH, EGG, STONE, IORE, MILK, CHEESE, AXE, BERRY, WOOD, IFENCE, ISPRINK, ICHEST, ISCARE, SWORD, ISAPL };
static const int hen[3][2] = { {150, 176}, {184, 200}, {120, 208} };
static int hen_x(int i, int t) { int a = (t / 3 + i * 70) % 160; return hen[i][0] + (a < 30 ? a : a < 80 ? 30 : a < 110 ? 110 - a : 0); }
#define held() (g.inv[g.tool])
enum { K_USE = 1, K_PREV = 2, K_NEXT = 4, K_INV = 8, K_BACK = 16, K_UP = 32, K_DOWN = 64, K_SAVE = 128, K_LEFT = 256, K_RIGHT = 512, K_MENU = 1024 };
enum { PLAY, INVENTORY, STORE, MENU, SETTINGS, CRAFT, STORAGE, HOUSEUP, FRIEND };
#define season() (g.winter ? 3 : (g.day - 1) / 7 % 3)
static const char *sname[4] = { "SPRING", "SUMMER", "AUTUMN", "WINTER" };
static const int cow[2][2] = { {64, 176}, {40, 204} };
enum { FARM, HOME, TOWN, MINE, VILLAGE, FOREST, LAKE };
static int coop; /* 0 alone, 1 host, 2 guest */
#define SAVEFILE (coop ? "coop.sav" : "farm.sav")
#define OUT (g.scene == FARM || g.scene == TOWN || g.scene == VILLAGE || g.scene >= FOREST)
static const struct { const char *name, *line; int x, y, girl; } folk[3] = {
    { "DID OSYP", "IN MY DAY WE DUG BY HAND", 130, 148, 0 }, { "BABA HANNA", "THE WELL WATER IS COLD AND SWEET", 268, 150, 1 }, { "NADIA", "MY SHEEP LOVE THIS GRASS", 340, 176, 1 } };
static int sx[3], sy[3], hurt;
static volatile int snd_f, snd_n, snd_mute, snd_menu = 1, menu_track = 1, kurt_track = 3;
#define MTRACK ((g.mtrack + 1) % 6)
#define KTRACK ((g.ktrack + 2) % 5 + 1)
static const char *tname[6] = { "GAME TUNE", "BOWIE", "TEEN SPIRIT", "UNPLUGGED", "ALL APOLOGIES", "LITHIUM" };
static void beep(int f, int n) { snd_f = f; snd_n = n; }

typedef struct {
    int magic, day, money, seeds, energy, x, y, tool, fruit, fish;
    int scene, winter, mute;
    unsigned char inv[36]; /* slots 0..8 = hotbar */
    int eggs, mins, rain, laid; /* added in V34: keep at the end so old saves still load */
    int stone, ore, talked, qnpc, qitem, qdone, hearts[8];
    int milk, cheese, bonus, milked, up_hoe, up_can, up_rod;
    unsigned char ctype[MH][MW];
    int wood, berries, tree_day[7], bush_day[6];
    int fence, sprink, chests, scare, house_up, store[9], store_bonus;
    int fbonus, forest_day[60], best, sapl;
    int mtrack, ktrack; /* chosen music */
    unsigned char map[MH][MW], crop[MH][MW]; /* crop: 0 none, 1..4 growth */
} Game;

/* not saved */
static int cur, picked = -1, screen_id, sel, tick, walk, swing, fishing, fish_t, moving;
static unsigned int rnd = 12345;

static Game g;
static unsigned char other[MH][MW], (*map)[MW];
static unsigned int world[512 * 272];
static int fade, sitting, quit;
static const char *place[7] = { "FARM", "HOME", "TOWN", "MINE", "VILLAGE", "FOREST", "LAKE" };
static struct { const char *name, *line[3]; int x, y, girl; unsigned int shirt, hair; } npc[8] = {
 { "MAX",   { "HI NEIGHBOUR", "I LOVE FISHING IN YOUR POND", "PRESS X AGAIN WHEN THE BITE COMES" }, 144, 150, 0, RGB(50,150,80), RGB(90,56,30) },
 { "IVAN",  { "GOOD TO SEE YOU", "THE SHOP HAS FRESH SEEDS", "WATER THEM AND THEN GO TO SLEEP" }, 368, 146, 0, RGB(200,120,40), RGB(30,30,30) },
 { "OLYA",  { "OH HELLO", "YOU LOOK TIRED", "SIT ON A BENCH AND REST FOR A WHILE" }, 190, 190, 1, RGB(220,80,140), RGB(232,190,80) },
 { "KATYA", { "WHAT A NICE DAY", "DO YOU LIKE OUR SQUARE", "IN WINTER WE PUT UP A BIG TREE" }, 300, 112, 1, RGB(140,90,200), RGB(160,60,40) },
 { "PETRO", { "I WORK ALL DAY", "A FRIED FISH GIVES ME ENERGY", "TRY EATING ONE FROM YOUR HOTBAR" }, 100, 118, 0, RGB(180,60,50), RGB(120,120,130) },
 { "TARAS", { "HEY FARMER", "RIPE FRUIT SELLS FOR 30 GOLD", "PICK IT WITH YOUR HAND" }, 384, 112, 0, RGB(60,130,170), RGB(200,130,50) },
 { "SOFIA", { "HI THERE", "I LIKE THE LAMPS AT THE SQUARE", "COME BACK TOMORROW" }, 96, 200, 1, RGB(60,170,160), RGB(60,36,28) },
 { "MARTA", { "WELCOME TO TOWN", "THE ROAD ON THE LEFT LEADS HOME", "HAVE A GOOD HARVEST" }, 392, 190, 1, RGB(230,190,60), RGB(120,60,30) } };
static int talk = -1, page, shown, popup;
static int holding, bar, vel, fpos, fgoal, prog, fly; /* fishing: bar and fish are 0..1000 from the bottom */
#define BAR (g.up_rod ? 400 : 280)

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

static int *stock(int it) { return it == FRUIT ? &g.fruit : it == FISH ? &g.fish : it == EGG ? &g.eggs : it == STONE ? &g.stone : it == IORE ? &g.ore : it == MILK ? &g.milk : it == CHEESE ? &g.cheese : it == BERRY ? &g.berries : it == WOOD ? &g.wood : NULL; }
static const char *iname(int it) { return it == FRUIT ? "FRUIT" : it == FISH ? "FISH" : it == EGG ? "EGG" : it == STONE ? "STONE" : it == MILK ? "MILK" : it == CHEESE ? "CHEESE" : it == BERRY ? "BERRY" : it == WOOD ? "WOOD" : "ORE"; }
static void show_item(int it) {
    if (!memchr(g.inv, it, 36)) { unsigned char *p = memchr(g.inv, NONE, 36); if (p) *p = it; }
}

/* choppable trees and berry bushes: the first four trees and three bushes are on the farm, the rest in the village */
static const int tpos[7][2] = { {16,11}, {17,13}, {14,3}, {19,4}, {8,11}, {19,12}, {27,4} };
static const int bpos[6][2] = { {9,4}, {11,4}, {16,3}, {9,4}, {18,4}, {26,11} };
static int hits, hit_tree = -1;

static void plant(unsigned char (*m)[MW], int village) {
    for (int i = village ? 4 : 0; i < (village ? 7 : 4); i++) {
        unsigned char *t = &m[tpos[i][1]][tpos[i][0]];
        int up = !g.tree_day[i] || g.day - g.tree_day[i] >= 3;
        int under = abs(tpos[i][0] * TS - g.x) < 18 && abs(tpos[i][1] * TS - g.y - 8) < 18;
        if (up && *t == GRASS && !under) { *t = TREE; g.tree_day[i] = 0; }
    }
    for (int i = village ? 3 : 0; i < (village ? 6 : 3); i++) {
        unsigned char *t = &m[bpos[i][1]][bpos[i][0]];
        if (*t == GRASS && !(abs(bpos[i][0] * TS - g.x) < 18 && abs(bpos[i][1] * TS - g.y - 8) < 18)) *t = BUSH;
    }
}

static int level = 1, fkind, wx_[3], wy_[3], whp[3], bite_cd, mhp[3];
static const struct { const char *name; int price, speed, drain; } fishes[5] = {
    { "PERCH", 20, 5, 1 }, { "CARP", 35, 6, 1 }, { "PIKE", 70, 8, 1 }, { "CATFISH", 120, 10, 2 }, { "GOLDEN FISH", 300, 13, 2 } };
static int ftree(int i, int *x, int *y) { /* 60 forest tree spots */
    *x = 8 + (i % 10) * 2 + (i / 10 & 1); *y = 2 + (i / 10) * 2 + (i / 10 > 2);
    return !(*y >= 6 && *y <= 9) && *y < MH - 2;
}

static void open_gap(unsigned char (*m)[MW], int x) { for (int y = 6; y <= 9; y++) m[y][x] = PATH; }

static void enter(int sc, int px, int py) {
    g.scene = sc; g.x = px; g.y = py; fade = 45; sitting = fishing = fly = 0;
    map = sc == FARM ? g.map : other;
    if (sc == FOREST) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
            other[y][x] = (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) ? TREE : GRASS;
            if ((y == 7 || y == 8) && x > 3) other[y][x] = PATH;
        }
        for (int i = 0; i < 60; i++) { int x, y; if (ftree(i, &x, &y) && (!g.forest_day[i] || g.day - g.forest_day[i] >= 2)) other[y][x] = TREE; }
        for (int y = 2; y < 5; y++) for (int x = 2; x < 6; x++) other[y][x] = CAVE;
        for (int i = 0; i < 3; i++) { wx_[i] = (8 + i * 8) * TS; wy_[i] = (i == 1 ? 11 : 6) * TS; whp[i] = 2; }
    } else if (sc == LAKE) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
            int dx = x - 17, dy = y - 9;
            other[y][x] = (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) ? TREE : dx * dx * 36 + dy * dy * 121 < 121 * 34 ? WATER : GRASS;
            if ((y == 7 || y == 8) && x < 6) other[y][x] = PATH;
        }
        for (int x = 6; x < 13; x++) other[8][x] = FLOOR; /* pier */
    } else if (sc == MINE) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
            int h = (x * 37 + y * 91 + x * y * 7 + g.day * 13 + level * 17) % 29;
            other[y][x] = (x < 6 || x > 23 || y < 3 || y > 13) ? WALL : h < 5 && y < 11 ? ROCK : h >= 7 && h < 8 + level / 3 && y < 11 ? ORE : FLOOR;
        }
        other[13][14] = other[13][15] = MAT;
        for (int i = 0; i < 3; i++) { sx[i] = (9 + i * 6) * TS; sy[i] = (5 + i % 2 * 3) * TS; mhp[i] = 1 + level / 4; }
        other[3][8 + level * 7 % 14] = LADDER;
        other[4][8 + level * 7 % 14] = FLOOR;
    } else if (sc == HOME) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++)
            other[y][x] = (x < 9 - g.house_up * 3 || x > 20 + g.house_up * 3 || y < 4 || y > 12) ? WALL : FLOOR;
        other[5][10] = other[6][10] = BED;
        other[8][16] = other[8][17] = TABLE;
        other[12][14] = other[12][15] = MAT;
        other[5][19] = CHEST;
        if (g.house_up > 1) for (int y = 5; y < 11; y++) other[y][5] = WALL, other[y][5] = y == 8 ? FLOOR : WALL;
    } else if (sc == VILLAGE) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
            other[y][x] = (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) ? TREE : GRASS;
            if ((y == 7 || y == 8) && x < MW - 1) other[y][x] = PATH;
        }
        for (int y = 1; y < 5; y++) for (int x = 0; x < 4; x++) other[y][3 + x] = other[y][11 + x] = other[y][21 + x] = HOUSE;
        other[10][14] = other[10][15] = other[11][14] = other[11][15] = XTREE; /* the well */
        plant(other, 1);
    } else if (sc == TOWN) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
            other[y][x] = (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) ? TREE : GRASS;
            if (y == 7 || y == 8 || (x > 8 && x < 21 && y > 5 && y < 13)) other[y][x] = PATH;
        }
        for (int y = 1; y < 5; y++) {
            for (int x = 5; x < 9; x++) other[y][x] = SHOP;
            for (int x = 21; x < 25; x++) other[y][x] = HOUSE;
            for (int x = 10; x < 14; x++) other[y][x] = other[y][x + 6] = HOUSE;
        }
        other[11][11] = other[11][12] = other[11][17] = other[11][18] = BENCH;
        other[10][14] = other[10][15] = other[11][14] = other[11][15] = XTREE;
    }
    if (sc == TOWN || sc == VILLAGE) { open_gap(other, 0); open_gap(other, MW - 1); }
    if (sc == FOREST) open_gap(other, MW - 1);
    if (sc == LAKE) open_gap(other, 0);
}

static void new_game(void) {
    memset(&g, 0, sizeof g);
    g.magic = MAGIC; g.mins = 360; g.day = 1; g.money = 50; g.seeds = 10; g.energy = 100;
    g.qnpc = 0; g.qitem = FISH; map = g.map; show_item(AXE); show_item(SWORD); g.scene = FARM; g.x = 4 * TS; g.y = 5 * TS;
    for (int i = 0; i < 7; i++) g.inv[i] = i + 1;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) g.map[y][x] = TREE;
    for (int y = 1; y < 5; y++) for (int x = 2; x < 6; x++) g.map[y][x] = HOUSE;
    open_gap(g.map, 0);
    g.map[4][7] = SIGN;
    static const int pond[6][2] = { {22,25}, {20,27}, {19,26}, {20,28}, {21,27}, {23,25} };
    for (int y = 1; y < 6; y++) for (int x = pond[y][0]; x <= pond[y][1]; x++) g.map[y + 9][x] = WATER;
    plant(g.map, 0);
    open_gap(g.map, MW - 1);
}

static void save_game(void) {
    FILE *f = fopen(SAVEFILE, "wb");
    if (!f) { say("SAVE ERROR"); return; }
    int ok = fwrite(&g, sizeof g, 1, f) == 1;
    if (fclose(f) != 0) ok = 0;
    say(ok ? "GAME SAVED" : "SAVE ERROR");
}

static void load_game(void) {
    static unsigned char fresh[MH][MW];
    memcpy(fresh, g.map, sizeof fresh);
    Game t;
    FILE *f = fopen(SAVEFILE, "rb");
    if (!f) return;
    t = g;
    if (fread(&t, 1, sizeof t, f) >= (size_t)((char *)&g.eggs - (char *)&g) && t.magic == MAGIC) g = t;
    fclose(f);
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            int a = fresh[y][x], b = g.map[y][x];
            if (a == HOUSE || a == CAVE || a == WATER || a == PATH || a == SIGN || (a == TREE && (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2))) g.map[y][x] = a;
            else if (b == SIGN || !(b <= WET || b >= FENCE)) g.map[y][x] = GRASS;
        }
}

static void sleep_day(void) {
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (g.map[y][x] == WET) {
                if (g.crop[y][x] && g.crop[y][x] < 4) g.crop[y][x]++;
                g.map[y][x] = SOIL;
            }
    g.day++; g.energy = 100;
    plant(g.map, 0);
    if (g.scene == VILLAGE) plant(other, 1); g.mins = 360; g.laid = g.milked = 0;
    rnd = rnd * 1103515245u + 12345u + g.day;
    g.rain = !g.winter && (rnd >> 16) % 4 == 0;
    if (g.rain)
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (g.map[y][x] == SOIL) g.map[y][x] = WET;
    for (int y = 1; y < MH - 1; y++) for (int x = 1; x < MW - 1; x++)
        if (g.map[y][x] == SPRINK)
            for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) if (g.map[y + j][x + i] == SOIL) g.map[y + j][x + i] = WET;
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (g.map[y][x] == SAPL2) g.map[y][x] = OAK; else if (g.map[y][x] == SAPL) g.map[y][x] = SAPL2;
    g.talked = 0; g.qdone = 0; g.qnpc = (rnd >> 8) % 8; g.qitem = (int[]){ FRUIT, FISH, EGG, IORE }[(rnd >> 4) % 4];
    char b[48];
    snprintf(b, sizeof b, "%s %s  %s WANTS %s", sname[season()], g.rain ? "RAIN" : "DAY", npc[g.qnpc].name, iname(g.qitem)); say(b);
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
                int it = held(), *n = stock(it);
                if (n && *n && it != STONE) {
                    char b[48];
                    (*n)--;
                    if (i == g.qnpc && it == g.qitem && !g.qdone) { g.qdone = 1; g.money += 100; g.hearts[i] += 3; snprintf(b, sizeof b, "QUEST DONE  PLUS 100 GOLD"); }
                    else { g.hearts[i] += 2; snprintf(b, sizeof b, "%s LIKES YOUR GIFT", npc[i].name); }
                    say(b); beep(880, 20);
                } else {
                    if (!(g.talked & (1 << i))) { g.talked |= 1 << i; g.hearts[i]++; }
                    talk = i; page = shown = 0; msgt = 0; beep(520, 12);
                }
                if (g.hearts[i] > 10) g.hearts[i] = 10;
                return;
            }
    if (g.scene == FARM)
        for (int i = 0; i < 3; i++)
            if (!(g.laid & (1 << i)) && abs(hen_x(i, tick) - g.x) < 22 && abs(hen[i][1] - g.y) < 22) {
                g.laid |= 1 << i; g.eggs++; beep(620, 8);
                if (!memchr(g.inv, EGG, 36)) { unsigned char *p = memchr(g.inv, NONE, 36); if (p) *p = EGG; }
                say("YOU GOT AN EGG"); return;
            }
    if (g.scene == FARM)
        for (int i = 0; i < 2; i++)
            if (!(g.milked & (1 << i)) && abs(cow[i][0] + 4 - g.x) < 28 && abs(cow[i][1] - g.y) < 24) {
                g.milked |= 1 << i; g.milk++; show_item(MILK); beep(220, 20); say("YOU GOT MILK"); return;
            }
    if (g.scene == TOWN && abs(g.x - 276) < 28 && abs(g.y - 180) < 30) { g.ktrack = (g.ktrack + 1) % 5; { char b[48]; snprintf(b, sizeof b, "NOW HE PLAYS  %s", tname[KTRACK]); say(b); } return; }
    if (g.scene == VILLAGE)
        for (int i = 0; i < 3; i++)
            if (abs(folk[i].x - g.x) < 26 && abs(folk[i].y - g.y) < 26) {
                char b[48];
                snprintf(b, sizeof b, "%s  %s", folk[i].name, folk[i].line); say(b); beep(520, 12); return;
            }
    unsigned char *t = &map[y][x];
    if (g.scene == FOREST && g.mins >= 1140 && (held() == SWORD || held() == AXE)) {
        for (int i = 0; i < 3; i++)
            if (whp[i] > 0 && abs(wx_[i] - g.x) < 30 && abs(wy_[i] - g.y) < 30) {
                swing = 20; beep(220, 10); whp[i] -= held() == SWORD ? 2 : 1;
                if (whp[i] <= 0) { g.money += 30; say("WOLF DOWN  PLUS 30"); }
                return;
            }
    }
    if (held() == SWORD) { swing = 20; beep(600, 4); if (g.scene != MINE && *t != CAVE) return; }
    if (g.scene == FARM && *t == SIGN) { screen_id = HOUSEUP; sel = 0; return; }
    if (g.scene == HOME && *t == CHEST) { screen_id = STORAGE; sel = 0; return; }
    if (g.scene == FARM && held() == AXE && (*t == SOIL || *t == WET)) { *t = GRASS; g.crop[y][x] = 0; swing = 20; beep(150, 8); say("BED REMOVED"); return; }
    if (g.scene == FARM && held() == ISAPL) { if (g.sapl && *t == GRASS) { g.sapl--; *t = SAPL; beep(260, 8); say("TREE PLANTED  2 DAYS"); } return; }
    if (g.scene == FARM && *t >= SAPL) {
        if (*t == OAK && held() == AXE) { *t = GRASS; g.wood += 8; show_item(WOOD); swing = 20; beep(90, 20); say("TIMBER  PLUS 8 WOOD"); }
        return;
    }
    if (g.scene == FARM && *t >= FENCE) {
        if (held() == AXE) {
            int it = IFENCE + (*t - FENCE);
            (*(*t == FENCE ? &g.fence : *t == SPRINK ? &g.sprink : *t == CHEST ? &g.chests : &g.scare))++;
            *t = GRASS; show_item(it); swing = 20; beep(150, 10); say("PICKED UP"); return;
        }
        if (*t == CHEST) { screen_id = STORAGE; sel = 0; return; }
        return;
    }
    if (g.scene == FARM && held() >= IFENCE) {
        int *n = held() == IFENCE ? &g.fence : held() == ISPRINK ? &g.sprink : held() == ICHEST ? &g.chests : &g.scare;
        if (*n && (*t == GRASS || *t == SOIL || *t == WET) && !g.crop[y][x]) { (*n)--; *t = FENCE + held() - IFENCE; beep(260, 8); }
        return;
    }
    if (*t == BUSH) {
        for (int i = g.scene == VILLAGE ? 3 : 0; i < (g.scene == VILLAGE ? 6 : 3); i++)
            if (bpos[i][0] == x && bpos[i][1] == y) {
                if (g.bush_day[i] == g.day) { say("NO BERRIES TODAY"); return; }
                g.bush_day[i] = g.day; g.berries += 3; show_item(BERRY); swing = 20; beep(700, 8); say("PICKED 3 BERRIES"); return;
            }
    }
    if (*t == TREE && held() == AXE && x > 0 && x < MW - 1 && y > 1 && y < MH - 2) {
        if (g.energy < 2) { say("TOO TIRED  GO SLEEP"); return; }
        if (hit_tree != y * MW + x) { hit_tree = y * MW + x; hits = 0; }
        swing = 20; g.energy -= 2; beep(120, 8);
        if (++hits < 3) { say("CHOP"); return; }
        for (int i = 0; i < 7; i++)
            if (tpos[i][0] == x && tpos[i][1] == y && (i >= 4) == (g.scene == VILLAGE)) g.tree_day[i] = g.day;
        for (int i = 0; i < 60; i++) { int fx, fy; if (g.scene == FOREST && ftree(i, &fx, &fy) && fx == x && fy == y) g.forest_day[i] = g.day; }
        *t = GRASS; hits = 0; hit_tree = -1; g.wood += 5; show_item(WOOD); beep(90, 25); say("TIMBER  PLUS 5 WOOD");
        return;
    }
    if (held() == BERRY && g.berries && *t == GRASS) {
        if (g.energy >= 100) { say("NOT HUNGRY"); return; }
        g.berries--; g.energy = g.energy > 90 ? 100 : g.energy + 10; beep(440, 10); say("YUMMY  PLUS 10 ENERGY"); return;
    }
    if (*t == TABLE) { screen_id = CRAFT; sel = 0; return; }
    if (*t == HOUSE && g.scene == FARM) { beep(300, 10); enter(HOME, 14 * TS + 8, 10 * TS); return; }
    if (*t == CAVE) { beep(200, 14); level = g.best / 5 * 5 + 1; enter(MINE, 14 * TS + 8, 11 * TS); return; }
    if (*t == LADDER && g.scene == MINE) { level++; if (level - 1 > g.best) { g.best = level - 1; if (g.best % 5 == 0) g.money += g.best * 20; } beep(350, 15); enter(MINE, 14 * TS + 8, 11 * TS); return; }
    if (g.scene == MINE) {
        if (held() != HOE && held() != SWORD) { say("USE HOE OR SWORD"); return; }
        swing = 20;
        for (int i = 0; i < 3; i++)
            if (sx[i] && abs(sx[i] - g.x) < 28 && abs(sy[i] - g.y) < 28) { beep(260, 12); mhp[i] -= held() == SWORD ? 2 : 1; if (mhp[i] <= 0) { sx[i] = 0; g.money += 20; say("SLIME DOWN  PLUS 20"); } return; }
        if (*t == ROCK || *t == ORE) {
            if (*t == ORE) { g.ore++; show_item(IORE); say("GOT ORE"); } else { g.stone++; show_item(STONE); say("GOT STONE"); }
            *t = FLOOR; g.energy -= 2; beep(140, 8);
        }
        return;
    }
    if (*t == BED && coop == 2) { say("ONLY THE HOST CAN SLEEP"); return; }
    if (*t == BED) { sleep_day(); fade = 60; beep(392, 30); return; }
    if (*t == BENCH) { sitting = 1; g.x = x * TS; g.y = y * TS - 6; dirx = 0; diry = 1; say("RESTING"); return; }
    if (*t == SHOP) { screen_id = STORE; sel = 0; return; }
    if (held() == FISH && g.fish) {
        if (g.energy >= 100) { say("NOT HUNGRY"); return; }
        g.fbonus -= g.fbonus / g.fish; g.fish--; g.energy = g.energy > 75 ? 100 : g.energy + 25;
        say("ATE A FISH  PLUS 25 ENERGY"); beep(440, 15); swing = 20; return;
    }
    if (held() == ROD && *t == WATER) {
        if (g.energy < 2) { say("TOO TIRED  GO SLEEP"); return; }
        rnd = rnd * 1103515245u + 12345u + tick;
        fishing = 1; fish_t = 60 + (rnd >> 16) % 150;
        say("WAIT FOR THE BITE"); swing = 20; g.energy -= 2; beep(600, 4);
        return;
    }
    if (g.scene != FARM) return;
    unsigned char *c = &g.crop[y][x];
    if (held() == HAND) {
        if (*c == 4) { *c = 0; g.fruit++; g.bonus += g.ctype[y][x] == 1 ? 15 : g.ctype[y][x] == 2 ? 30 : 0; swing = 12; say("FRUIT IN BAG"); }
        return;
    }
    if (held() == NONE || held() == AXE || held() >= FRUIT) return;

    if (g.energy < 2) { say("TOO TIRED  GO SLEEP"); return; }
    if (held() == HOE && *t == GRASS) *t = SOIL;
    else if (held() == CAN && *t == SOIL) *t = WET;
    else if (held() == SEED && (*t == SOIL || *t == WET) && !*c) {
        if (!g.seeds) { say("NO SEEDS"); return; }
        g.seeds--; *c = 1; g.ctype[y][x] = season() % 3; g.money += 15; say("PLANTED  PLUS 15");
    } else if (held() == ROD && *t == WATER) {
        rnd = rnd * 1103515245u + 12345u + tick;
        fishing = 1; fish_t = 60 + (rnd >> 16) % 150;
        say("WAIT FOR THE BITE");
    } else return;
    if ((held() == HOE && g.up_hoe) || (held() == CAN && g.up_can))
        for (int k = 1; k < 3; k++) {
            int ux = x + dirx * k, uy = y + diry * k;
            if (ux < 0 || uy < 0 || ux >= MW || uy >= MH) break;
            if (held() == HOE && g.map[uy][ux] == GRASS) g.map[uy][ux] = SOIL;
            if (held() == CAN && g.map[uy][ux] == SOIL) g.map[uy][ux] = WET;
        }
    swing = 20; beep(held() == CAN ? 900 : 180, 8);
    g.energy -= 2;
}

static void craft_pick(void) {
    const char *r = "NOT ENOUGH";
    if (sel == 0 && g.milk >= 2) { g.milk -= 2; g.cheese++; show_item(CHEESE); r = "CHEESE MADE"; }
    else if (sel == 1 && g.eggs && g.milk) { g.eggs--; g.milk--; g.energy = 100; r = "OMELET  FULL ENERGY"; }
    else if (sel == 2 && !g.up_hoe && g.stone >= 10) { g.stone -= 10; g.up_hoe = 1; r = "HOE UPGRADED"; }
    else if (sel == 3 && !g.up_can && g.stone >= 10 && g.ore >= 2) { g.stone -= 10; g.ore -= 2; g.up_can = 1; r = "CAN UPGRADED"; }
    else if (sel == 4 && !g.up_rod && g.ore >= 5) { g.ore -= 5; g.up_rod = 1; r = "ROD UPGRADED"; }
    else if (sel == 5 && g.wood >= 2) { g.wood -= 2; g.fence++; show_item(IFENCE); r = "FENCE MADE"; }
    else if (sel == 6 && g.wood >= 20) { g.wood -= 20; g.chests++; show_item(ICHEST); r = "CHEST MADE"; }
    else if (sel == 7 && g.wood >= 5 && g.ore >= 2) { g.wood -= 5; g.ore -= 2; g.sprink++; show_item(ISPRINK); r = "SPRINKLER MADE"; }
    else if (sel == 8 && g.wood >= 10) { g.wood -= 10; g.scare++; show_item(ISCARE); r = "SCARECROW MADE"; }
    else if (sel == 9 && !g.house_up && g.wood >= 60 && g.stone >= 20 && g.house_up == 0 && g.money >= 500) { g.wood -= 60; g.stone -= 20; g.money -= 500; g.house_up = 1; r = "HOUSE UPGRADED"; enter(HOME, 14 * TS + 8, 10 * TS); screen_id = PLAY; }
    else if (sel == 10) { screen_id = PLAY; return; }
    say(r); beep(700, 10);
}

static void store_pick(void) {
    if (sel == 0 || sel == 1) {
        int n = sel ? 5 : 1;
        if (g.money >= 10 * n) { g.money -= 10 * n; g.seeds += n; say("SEEDS BOUGHT"); }
        else say("NO MONEY");
    } else if (sel == 2) {
        if (g.fruit) { g.money += 30 * g.fruit + g.bonus; g.fruit = g.bonus = 0; say("FRUIT SOLD"); }
        else say("NO FRUIT");
    } else if (sel == 3) {
        if (g.fish) { g.money += 20 * g.fish + g.fbonus; g.fish = g.fbonus = 0; say("FISH SOLD"); }
        else say("NO FISH");
    } else if (sel == 4) {
        int sum = 15 * g.eggs + 2 * g.stone + 25 * g.ore + 40 * g.milk + 100 * g.cheese + 5 * g.wood + 8 * g.berries;
        if (sum) { g.money += sum; g.eggs = g.stone = g.ore = g.milk = g.cheese = g.wood = g.berries = 0; say("SOLD"); }
        else say("NOTHING TO SELL");
    } else if (sel == 5) {
        if (g.money >= 60) { g.money -= 60; g.sapl++; show_item(ISAPL); say("TREE BOUGHT"); } else say("NO MONEY");
    } else screen_id = PLAY;
}

static int solid(int px, int py) {
    if (px < 0 || py < 0 || px >= MW * TS || py >= MH * TS) return 1;
    int t = map[py / TS][px / TS];
    return (t >= WATER && t < FLOOR) || t >= FENCE;
}

static void move(int dx, int dy) {
    if (!dx && !dy) return;
    dirx = dx; diry = dx ? 0 : dy;
    int nx = g.x + dx * 2, ny = g.y + dy * 2;
    /* feet hitbox */
    if (!solid(nx + 3, g.y + 10) && !solid(nx + 12, g.y + 10) && !solid(nx + 3, g.y + 15) && !solid(nx + 12, g.y + 15)) g.x = nx;
    if (!solid(g.x + 3, ny + 10) && !solid(g.x + 12, ny + 10) && !solid(g.x + 3, ny + 15) && !solid(g.x + 12, ny + 15)) g.y = ny;
}

#include "net.h"

static void begin(int role) {
    if (role == coop) return;
    save_game();
    if (coop) net_stop();
    coop = 0;
    if (role && !net_start()) role = 0;
    int w = g.winter, m = g.mute;
    coop = role;
    new_game(); g.winter = w; g.mute = m;
    load_game();
    show_item(AXE); show_item(SWORD);
    enter(g.scene, g.x, g.y); shadow_copy(); mate_age = 9999;
    say(role == 1 ? "HOSTING  WAIT FOR YOUR FRIEND" : role == 2 ? "LOOKING FOR THE HOST" : "PLAYING ALONE");
}

static void update(int hit, int dx, int dy) {
    tick++;
    if (swing) swing--;
    moving = 0;
    if (fade) { fade--; return; }
    if (screen_id == MENU || screen_id == SETTINGS || screen_id == FRIEND) {
        int n = screen_id == MENU ? 5 : screen_id == FRIEND ? 4 : screen_id == SETTINGS ? 4 : 3;
        if (hit & K_UP) { sel = (sel + n - 1) % n; beep(600, 4); }
        if (hit & K_DOWN) { sel = (sel + 1) % n; beep(600, 4); }
        if (screen_id == FRIEND) {
            if ((hit & K_BACK) || ((hit & K_USE) && sel == 3)) { screen_id = MENU; sel = 3; }
            else if (hit & K_USE) { begin(sel == 0 ? 1 : sel == 1 ? 2 : 0); screen_id = PLAY; fade = 30; }
        } else if (screen_id == SETTINGS) {
            if ((hit & K_USE) && sel == 0) g.winter ^= 1;
            if ((hit & K_USE) && sel == 1) g.mute ^= 1;
            if ((hit & K_USE) && sel == 2) g.mtrack = (g.mtrack + 1) % 6;
            if (((hit & K_USE) && sel == 3) || (hit & K_BACK)) { screen_id = MENU; sel = 2; }
        } else if (hit & K_USE) {
            if (sel == 0) { screen_id = PLAY; fade = 30; }
            if (sel == 1) { if (coop) begin(0); int w = g.winter, m = g.mute; new_game(); g.winter = w; g.mute = m; screen_id = PLAY; fade = 30; }
            if (sel == 2) { screen_id = SETTINGS; sel = 0; }
            if (sel == 3) { screen_id = FRIEND; sel = 0; }
            if (sel == 4) { save_game(); quit = 1; }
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
    if (screen_id == HOUSEUP) {
        if (hit & K_USE) {
            int w = g.house_up ? 150 : 60, m = g.house_up ? 1000 : 500;
            if (g.house_up < 2 && g.wood >= w && g.money >= m) { g.wood -= w; g.money -= m; g.house_up++; say("HOUSE UPGRADED"); beep(880, 30); screen_id = PLAY; }
            else say(g.house_up < 2 ? "NOT ENOUGH" : "HOUSE IS FINISHED");
        }
        if (hit & K_BACK) screen_id = PLAY;
        return;
    }
    if (screen_id == STORAGE) {
        static const int kind[9] = { FRUIT, FISH, EGG, STONE, IORE, MILK, CHEESE, BERRY, WOOD };
        if (hit & (K_UP | K_DOWN)) sel ^= 1;
        if (hit & K_USE) {
            for (int i = 0; i < 9; i++) {
                int *n = stock(kind[i]);
                if (sel == 0) { g.store[i] += *n; *n = 0; }
                else if (g.store[i]) { *n += g.store[i]; g.store[i] = 0; show_item(kind[i]); }
            }
            if (sel == 0) { g.store_bonus += g.bonus; g.bonus = 0; } else { g.bonus += g.store_bonus; g.store_bonus = 0; }
            beep(500, 8);
        }
        if (hit & K_BACK) screen_id = PLAY;
        return;
    }
    if (screen_id == CRAFT) {
        if (hit & K_UP) sel = (sel + 10) % 11;
        if (hit & K_DOWN) sel = (sel + 1) % 11;
        if (hit & K_USE) craft_pick();
        if (hit & K_BACK) screen_id = PLAY;
        return;
    }
    if (screen_id == STORE) {
        if (hit & K_UP) sel = (sel + 6) % 7;
        if (hit & K_DOWN) sel = (sel + 1) % 7;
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
    if (fly) {
        if (--fly == 0) { char b[48]; g.fish++; g.fbonus += fishes[fkind].price - 20; show_item(FISH); snprintf(b, sizeof b, "%s  WORTH %d", fishes[fkind].name, fishes[fkind].price); say(b); beep(784, 20); }
        return;
    }
    if (fishing == 3) {
        vel += holding ? 2 : -2;
        vel = vel > 16 ? 16 : vel < -16 ? -16 : vel;
        bar += vel;
        if (bar < 0) { bar = 0; vel = -vel / 2; }
        if (bar > 1000 - BAR) { bar = 1000 - BAR; vel = 0; }
        if (--fish_t <= 0) {
            rnd = rnd * 1103515245u + 12345u;
            fgoal = (rnd >> 16) % 960 + 20; fish_t = 30 + (rnd >> 8) % 45;
        }
        { int v = fishes[fkind].speed; fpos += fgoal > fpos + v ? v : fgoal < fpos - v ? -v : 0; }
        if (fpos >= bar && fpos <= bar + BAR) { prog++; if (tick % 8 == 0) beep(330 + prog * 2, 1); }
        else prog -= fishes[fkind].drain;
        if (prog >= 240) { fishing = 0; fly = 45; beep(523, 12); }
        else if (prog <= 0 || (hit & K_BACK)) { fishing = 0; say("IT GOT AWAY"); beep(150, 20); }
        return;
    }
    if (fishing) {
        fish_t--;
        if (hit & K_USE) {
            if (fishing == 2) { int r = (rnd >> 12) % 100; fkind = g.scene == LAKE ? (r < 30 ? 0 : r < 55 ? 1 : r < 77 ? 2 : r < 93 ? 3 : 4) : r < 70 ? 0 : 1; fishing = 3; bar = 100; vel = 0; fpos = fgoal = 250; prog = 70; fish_t = 30; msgt = 0; beep(660, 8); }
            else { fishing = 0; say("TOO EARLY"); }
        } else if (hit & K_BACK) fishing = 0;
        else if (fish_t <= 0) {
            if (fishing == 1) { fishing = 2; fish_t = 45; say("BITE  PRESS X"); beep(880, 10); }
            else { fishing = 0; say("IT GOT AWAY"); }
        }
        return;
    }
    if (sitting) {
        if (dx || dy) { sitting = 0; g.y += 18; }
        else { if (tick % 20 == 0 && g.energy < 100) g.energy++; return; }
    }
    if (coop != 2 && tick % 40 == 0 && ++g.mins >= 1560) { sleep_day(); fade = 60; }
    if (g.scene == FARM && g.x < 4) { enter(FOREST, 28 * TS - 12, g.y); return; }
    if (g.scene == FOREST && g.x > 29 * TS - 14) { enter(FARM, TS + 4, g.y); return; }
    if (g.scene == VILLAGE && g.x > 29 * TS - 14) { enter(LAKE, TS + 4, g.y); return; }
    if (g.scene == LAKE && g.x < 4) { enter(VILLAGE, 28 * TS - 12, g.y); return; }
    if (g.scene == FOREST && g.mins >= 1140) {
        if (bite_cd) bite_cd--;
        for (int i = 0; i < 3; i++) {
            if (whp[i] <= 0) continue;
            if (tick % 2 == 0 && abs(wx_[i] - g.x) < 150) {
                if (!solid(wx_[i] + (g.x > wx_[i] ? 9 : 7), wy_[i] + 12)) wx_[i] += g.x > wx_[i] ? 1 : -1;
                if (!solid(wx_[i] + 8, wy_[i] + 12 + (g.y > wy_[i] ? 1 : -1))) wy_[i] += g.y > wy_[i] ? 1 : -1;
            }
            if (!bite_cd && abs(wx_[i] - g.x) < 11 && abs(wy_[i] - g.y) < 11) { g.energy -= 12; bite_cd = 70; say("A WOLF BIT YOU"); beep(100, 20); }
        }
        if (g.energy <= 0) { sleep_day(); g.energy = 50; enter(HOME, 14 * TS + 8, 8 * TS); return; }
    }
    if (g.scene == MINE) {
        if (hurt) hurt--;
        for (int i = 0; i < 3; i++) {
            if (!sx[i]) continue;
            if (tick % 3 == 0) {
                int nx = sx[i] + (g.x > sx[i] ? 1 : -1), ny = sy[i] + (g.y > sy[i] ? 1 : -1);
                if (!solid(nx + 8, sy[i] + 12)) sx[i] = nx;
                if (!solid(sx[i] + 8, ny + 12)) sy[i] = ny;
            }
            if (!hurt && abs(sx[i] - g.x) < 10 && abs(sy[i] - g.y) < 10) { g.energy -= 10; hurt = 60; say("A SLIME HIT YOU"); beep(110, 20); }
        }
        if (g.energy <= 0) { sleep_day(); g.energy = 50; enter(HOME, 14 * TS + 8, 8 * TS); return; }
        if (g.y > 12 * TS - 6 && g.x > 13 * TS && g.x < 16 * TS) { enter(FOREST, 4 * TS - 8, 5 * TS); return; }
    }
    moving = dx || dy;
    move(dx, dy);
    if (moving && ++walk % 14 == 0) beep(90, 2);
    if (g.scene == FARM && g.x > 29 * TS - 14) { enter(TOWN, TS + 4, g.y); return; }
    if (g.scene == TOWN && g.x > 29 * TS - 14) { enter(VILLAGE, TS + 4, g.y); return; }
    if (g.scene == VILLAGE && g.x < 4) { enter(TOWN, 28 * TS - 12, g.y); return; }
    if (g.scene == TOWN && g.x < 4) { enter(FARM, 28 * TS - 12, g.y); return; }
    if (g.scene == HOME && g.y > 11 * TS - 4 && g.x > 13 * TS && g.x < 16 * TS) { enter(FARM, 4 * TS, 5 * TS); return; }
    if (hit & K_PREV) { g.tool = (g.tool + 8) % 9; popup = 80; beep(500, 2); }
    if (hit & K_NEXT) { g.tool = (g.tool + 1) % 9; popup = 80; beep(560, 2); }
    if (hit & K_INV) { screen_id = INVENTORY; cur = g.tool; return; }
    if (hit & K_USE) action();
    if (hit & K_SAVE) { save_game(); beep(800, 10); }
    if (hit & K_MENU) { save_game(); screen_id = MENU; sel = 0; }
}

static void shade(int cx, int cy, int rx, int ry);

static void draw_tile(int x, int y) {
    int px = x * TS, py = y * TS, t = map[y][x], c = g.scene == FARM ? g.crop[y][x] : 0, wn = g.winter;
    if (g.scene == MINE) {
        int h = (x * 37 + y * 91) % 23;
        rect(px, py, TS, TS, t == WALL ? RGB(38, 30, 40) : (x + y) & 1 ? RGB(104, 86, 82) : RGB(110, 92, 86));
        rect(px + h % 12, py + h % 9 + 3, 3, 2, t == WALL ? RGB(58, 48, 60) : RGB(136, 116, 106));
        if (t == MAT) rect(px, py + 3, TS, 11, RGB(150, 100, 50));
        if (t == ROCK || t == ORE) {
            disc(px + 8, py + 9, 7, RGB(52, 46, 58)); disc(px + 8, py + 8, 6, RGB(146, 142, 156)); disc(px + 6, py + 6, 3, RGB(184, 180, 194));
            if (t == ORE) for (int i = 0; i < 4; i++) rect(px + 4 + i * 5 % 9, py + 5 + i * 3 % 8, 3, 2, (tick / 15 + i) & 3 ? RGB(250, 190, 40) : RGB(255, 250, 190));
        }
        return;
    }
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
    if (t == SIGN) { rect(px + 7, py + 7, 3, 9, RGB(96,60,36)); rect(px, py, 16, 10, RGB(96,60,36)); rect(px + 1, py + 1, 14, 8, RGB(232,190,120)); rect(px + 7, py + 2, 2, 6, RGB(40,130,60)); rect(px + 5, py + 4, 6, 2, RGB(40,130,60)); }
    if (t == SAPL || t == SAPL2) { int hh = t == SAPL ? 5 : 9; rect(px + 7, py + 15 - hh, 2, hh, RGB(110,72,42)); disc(px + 8, py + 14 - hh, hh / 2, RGB(52,134,60)); }
    if (t == LADDER) { rect(px + 1, py + 1, 14, 14, RGB(18,12,20)); rect(px + 3, py + 2, 2, 13, RGB(180,124,70)); rect(px + 11, py + 2, 2, 13, RGB(180,124,70)); for (int k = 4; k < 15; k += 3) rect(px + 3, py + k, 10, 1, RGB(200,148,90)); }
    if (t == FLOOR && g.scene == LAKE) { rect(px, py, 16, 16, RGB(150,100,60)); rect(px, py, 16, 2, RGB(196,140,86)); rect(px + 7, py, 1, 16, RGB(96,60,36)); }
    if (t == FENCE) { shade(px + 8, py + 14, 8, 3); rect(px, py + 5, 16, 3, RGB(168,112,66)); rect(px, py + 10, 16, 3, RGB(168,112,66)); rect(px + 2, py + 1, 4, 15, RGB(96,60,36)); rect(px + 3, py + 2, 2, 13, RGB(196,140,86)); rect(px + 11, py + 1, 4, 15, RGB(96,60,36)); rect(px + 12, py + 2, 2, 13, RGB(196,140,86)); }
    if (t == CHEST) { shade(px + 8, py + 14, 8, 3); rect(px + 1, py + 3, 14, 13, RGB(80,46,28)); rect(px + 2, py + 4, 12, 4, RGB(196,130,68)); rect(px + 2, py + 9, 12, 6, RGB(164,104,54)); rect(px + 7, py + 7, 3, 4, RGB(250,208,70)); }
    if (t == SPRINK) { shade(px + 8, py + 13, 6, 3); disc(px + 8, py + 10, 5, RGB(90,96,116)); disc(px + 8, py + 9, 4, RGB(190,198,216)); rect(px + 7, py + 3, 3, 6, RGB(90,96,116)); rect(px + 4, py + 3, 9, 2, RGB(236,178,36)); if (g.mins < 480) for (int k = 0; k < 6; k++) rect(px + 8 + (k - 3) * (2 + tick / 4 % 3), py + 2 + (tick + k * 3) % 8, 2, 2, RGB(150,214,255)); }
    if (t == SCARE) { shade(px + 8, py + 15, 7, 3); rect(px + 7, py - 2, 3, 18, RGB(120,80,46)); rect(px, py + 2, 16, 3, RGB(120,80,46)); rect(px + 4, py + 2, 9, 8, RGB(188,64,52)); disc(px + 8, py - 4, 4, RGB(236,206,140)); rect(px + 2, py - 8, 13, 2, RGB(196,150,60)); rect(px + 5, py - 12, 7, 4, RGB(196,150,60)); rect(px + 6, py - 5, 1, 2, RGB(30,20,20)); rect(px + 10, py - 5, 1, 2, RGB(30,20,20)); rect(px, py + 5, 2, 3, RGB(240,210,100)); rect(px + 14, py + 5, 2, 3, RGB(240,210,100)); }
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
        if (c == 4) { int ct = g.ctype[y][x]; disc(px + 8 + sw, py + 4 + (ct == 2), ct == 2 ? 6 : 4, ct == 0 ? RGB(236, 220, 236) : ct == 1 ? RGB(228, 60, 36) : RGB(240, 134, 24)); rect(px + 6 + sw, py + 2, 2, 2, RGB(255, 180, 110)); }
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
            static const unsigned int autumn[4] = { RGB(150,112,44), RGB(172,128,46), RGB(194,146,50), RGB(214,168,58) };
            unsigned int c = g.winter ? snow[k] : season() == 2 ? autumn[k] : green[k];
            int w = noise(x, y, 9) / 40 - 3, d = 99;
            if (g.scene == FARM) {
                if (x >= 66 && abs(y - 128 + w) < d) d = abs(y - 128 + w);
                if (y >= 78 && y < 134 && abs(x - 72 + w) < d) d = abs(x - 72 + w);
                if (d < 10) c = d > 7 ? dark(c) + 0x00203040 : dirt[hsh(x / 2, y / 2) % 3];
            } else if (g.scene == VILLAGE) {
                if (abs(y - 128 + w) < 14) c = abs(y - 128 + w) > 11 ? dark(c) + 0x00203040 : dirt[hsh(x / 2, y / 2) % 3];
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
        if (ground[y * 512 + x] != (g.winter ? snow[2] : season() == 2 ? RGB(194,146,50) : green[2])) continue;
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
    unsigned int roof = shop == 3 ? RGB(112, 72, 156) : shop == 2 ? RGB(206, 164, 76) : shop ? RGB(62, 108, 176) : RGB(180, 64, 54), wall = shop == 2 ? RGB(244, 240, 228) : shop ? RGB(236, 210, 158) : RGB(232, 190, 134);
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
    if (shop == 1) {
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
    disc(x + 8, y + 16, 4, g.scene == HOME ? RGB(150, 104, 66) : g.scene == MINE ? RGB(72, 58, 56) : g.winter ? RGB(188, 204, 228) : RGB(70, 138, 58));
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
        if (held() == HOE || held() == ROD || held() == AXE || held() == SWORD) {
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

static int cover;

/* a little pixel musician on a bench: green cardigan, white oval glasses, acoustic guitar. 28x34, k = pixel size */
static void musician(int x, int y) {
    unsigned int ink = RGB(44,28,30), hair = RGB(222,188,100), green = RGB(104,132,72), wood = RGB(232,164,74);
    person(x, y, green, hair, 0, -1, 0, 1);
    int top = y - 5 - ((tick / 30) & 1), strum = (tick / 9) & 1;
    rect(x + 1, top + 4, 3, 10, hair); rect(x + 12, top + 4, 3, 10, hair); /* long hair */
    rect(x + 3, top + 6, 4, 3, RGB(255,255,255)); rect(x + 9, top + 6, 4, 3, RGB(255,255,255)); rect(x + 7, top + 7, 2, 1, RGB(255,255,255));
    rect(x + 4, top + 7, 2, 1, ink); rect(x + 10, top + 7, 2, 1, ink);
    if ((tick / 7) & 1) rect(x + 7, top + 10, 2, 2, ink);
    rect(x + 7, top + 12, 2, 4, RGB(232,226,206)); /* shirt under the cardigan */
    disc(x + 5, y + 11, 4, ink); disc(x + 5, y + 11, 3, wood); disc(x + 8, y + 10, 2, wood); rect(x + 5, y + 11, 2, 2, ink);
    for (int i = 0; i < 9; i++) rect(x + 8 + i, y + 10 - i / 2, 2, 2, RGB(116,72,42));
    rect(x + 16, y + 4, 3, 3, ink);
    rect(x + 3 + strum, y + 10 + strum, 2, 2, RGB(248,204,164)); rect(x + 13, y + 7, 2, 2, RGB(248,204,164));
    for (int i = 0; i < 2; i++) { int q = (tick + i * 45) % 90, nx = x + 18 + i * 4, ny = y - q / 8; rect(nx, ny, 3, 3, RGB(255,244,170)); rect(nx + 2, ny - 5, 1, 6, RGB(255,244,170)); }
}

static void scene(void) {
    unsigned int *screen = fb; fb = world;
    if (OUT) {
        if (baked != g.scene * 8 + season()) { bake(); baked = g.scene * 8 + season(); }
        memcpy(world, ground, sizeof world);
    }
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) draw_tile(x, y);
    if (OUT) for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (map[y][x] == TREE) shade(x * TS + 11, y * TS + 14, 10, 4);
    if (OUT) for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (map[y][x] == TREE || (g.scene == FARM && map[y][x] == OAK)) tree(x * TS + (swing && hit_tree == y * MW + x ? (swing & 2) - 1 : 0), y * TS, x + y);
    if (g.scene == FARM || g.scene == VILLAGE) {
        int v = g.scene == VILLAGE;
        for (int i = v ? 4 : 0; i < (v ? 7 : 4); i++)
            if (g.tree_day[i] && map[tpos[i][1]][tpos[i][0]] == GRASS) {
                int px = tpos[i][0] * TS, py = tpos[i][1] * TS;
                shade(px + 9, py + 13, 8, 3); rect(px + 4, py + 7, 9, 7, RGB(96,60,36)); disc(px + 8, py + 7, 4, RGB(206,164,110)); disc(px + 8, py + 7, 2, RGB(160,116,72));
            }
        for (int i = v ? 3 : 0; i < (v ? 6 : 3); i++)
            if (map[bpos[i][1]][bpos[i][0]] == BUSH) {
                int px = bpos[i][0] * TS + 8, py = bpos[i][1] * TS + 8;
                bush(px, py, 2);
                if (g.bush_day[i] != g.day) for (int k = 0; k < 6; k++) disc(px - 7 + k * 3, py - 3 + (k * 5) % 8, 1, RGB(150,40,170));
                else rect(px - 8, py - 6, 17, 1, RGB(40,100,50));
            }
    }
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
            static const int lx[4] = { 352, 420, 438, 370 }, ly[4] = { 170, 178, 200, 214 };
            int b = (tick / 25 + i) & 1;
            if (!g.winter) { disc(lx[i], ly[i] + b, 5, RGB(40,128,70)); rect(lx[i], ly[i] + b - 1, 6, 2, RGB(52,126,208)); if (i & 1) disc(lx[i] - 2, ly[i] + b - 1, 2, RGB(248,160,200)); }
            int rx = 318 + i * 9, ry = 176 + (i & 1) * 12 + i * 6, sw = (tick / 18 + i) & 1;
            rect(rx + sw, ry - 12, 1, 12, RGB(70,140,56)); rect(rx + 4, ry - 8, 1, 9, RGB(96,164,60)); rect(rx + sw - 1, ry - 15, 3, 5, RGB(130,82,44));
        }
        for (int i = 0; i < 14; i++) {
            int wx = 312 + i * 41 % 140, wy = 136 + i * 29 % 88;
            if (map[wy / TS][wx / TS] == WATER && (tick / 6 + i * 5) % 24 < 6) { rect(wx - 2, wy, 5, 1, RGB(255, 255, 255)); rect(wx, wy - 2, 1, 5, RGB(255, 255, 255)); }
        }
        for (int x = 16; x <= 112; x += 16) { rect(x, 162, 3, 12, RGB(130,84,48)); rect(x, 226, 3, 12, RGB(130,84,48)); }
        rect(16, 165, 99, 2, RGB(186,130,80)); rect(16, 230, 99, 2, RGB(186,130,80)); rect(16, 165, 3, 66, RGB(130,84,48));
        for (int i = 0; i < 2; i++) {
            int x = cow[i][0], y = cow[i][1], chew = (tick / 16 + i * 2) % 6 < 2;
            shade(x + 12, y + 16, 15, 3);
            for (int k = 0; k < 4; k++) { rect(x + 2 + k * 6, y + 8, 3, 9, RGB(60, 40, 34)); rect(x + 3 + k * 6, y + 8, 1, 7, RGB(240, 232, 220)); }
            rect(x, y - 3, 24, 15, RGB(60, 40, 34)); rect(x + 1, y - 2, 22, 13, RGB(248, 242, 232));
            disc(x + 7, y + 2, 4, RGB(96, 62, 46)); disc(x + 17, y + 6, 3, RGB(96, 62, 46)); rect(x + 13, y + 11, 6, 3, RGB(240, 150, 160));
            int hx = x + 26, hy = y - 2 + chew * 2;
            disc(hx, hy, 7, RGB(60, 40, 34)); disc(hx, hy, 6, RGB(248, 242, 232)); rect(hx - 4, hy + 2, 10, 5, RGB(240, 166, 170));
            rect(hx - 6, hy - 8, 2, 4, RGB(220, 200, 150)); rect(hx + 4, hy - 8, 2, 4, RGB(220, 200, 150));
            rect(hx - 2, hy - 2, 2, 2, RGB(30, 20, 20)); rect(hx + 3, hy - 2, 2, 2, RGB(30, 20, 20));
            if (!(g.milked & (1 << i))) disc(x + 12, y - 12 + ((tick / 20) & 1), 3, RGB(200, 230, 255));
        }
        for (int i = 0; i < 3; i++) {
            int x = hen_x(i, tick), y = hen[i][1], a = (tick / 3 + i * 70) % 160, way = a >= 80 && a < 110 ? -1 : 1;
            int peck = (a >= 30 && a < 80) && (tick / 12 + i) % 3 == 0;
            shade(x + 8, y + 15, 8, 3);
            rect(x + 6, y + 12, 1, 4, RGB(230, 150, 30)); rect(x + 10, y + 12, 1, 4, RGB(230, 150, 30));
            disc(x + 8, y + 9, 6, RGB(70, 50, 50)); disc(x + 8, y + 9, 5, RGB(250, 246, 236)); disc(x + 8 - way * 2, y + 10, 2, RGB(214, 206, 196));
            int hx = x + 8 + way * 5, hy = y + 4 + peck * 6;
            disc(hx, hy, 3, RGB(250, 246, 236)); rect(hx - 1, hy - 5, 3, 2, RGB(220, 50, 50));
            rect(hx + way * 3, hy, 2, 2, RGB(240, 160, 30)); rect(hx + way, hy - 1, 1, 1, RGB(20, 20, 20));
            if (!(g.laid & (1 << i))) { disc(x + 8, y - 6 + ((tick / 20) & 1), 3, RGB(255, 236, 150)); rect(x + 7, y - 8 + ((tick / 20) & 1), 1, 2, RGB(255, 255, 255)); }
        }
        building(2 * TS, g.house_up ? 3 : 0);
        if (g.house_up) { rect(52, 2, 28, 10, RGB(56,34,30)); rect(54, 4, 24, 8, RGB(232,190,134)); disc(66, 8, 3, RGB(140,210,240)); rect(27, 78, 14, 5, RGB(180,120,70)); rect(91, 78, 14, 5, RGB(180,120,70)); }
        bush(24, 76, 1); bush(105, 76, 2);
    } else if (g.scene == MINE) {
        for (int i = 0; i < 3; i++) if (sx[i]) {
            int q = (tick / 10 + i) & 1;
            disc(sx[i] + 8, sy[i] + 9 + q, 7 - q, RGB(30, 100, 60)); disc(sx[i] + 8, sy[i] + 9 + q, 6 - q, RGB(90, 214, 110));
            rect(sx[i] + 5, sy[i] + 7 + q, 2, 3, RGB(20, 40, 30)); rect(sx[i] + 10, sy[i] + 7 + q, 2, 3, RGB(20, 40, 30)); rect(sx[i] + 4, sy[i] + 5 + q, 3, 1, RGB(210, 255, 210));
        }
        glow(g.x + 8, g.y + 6, 52);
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
        if (g.house_up) {
            rect(100, 62, 40, 36, RGB(90,56,34)); for (int i = 0; i < 12; i++) { rect(103 + i % 6 * 6, 66 + i / 6 * 16, 4, 12, i % 3 ? RGB(190,60,60) : RGB(60,110,180)); }
            for (int i = 0; i < 2; i++) { int px = 104 + i * 250; rect(px, 168, 16, 14, RGB(170,90,60)); disc(px + 8, 162, 10, RGB(48,130,60)); disc(px + 4, 158, 4, RGB(100,180,80)); }
            rect(330, 70, 40, 24, RGB(120,60,110)); rect(334, 74, 32, 12, RGB(170,100,160));
        }
        for (int i = 0; i < 3; i++) { int px = 160 + i * 68; rect(px, 34, 22, 18, RGB(150,100,50)); rect(px + 3, 37, 16, 12, i == 1 ? RGB(250,200,120) : RGB(120,190,220)); rect(px + 3, 45, 16, 4, RGB(80,150,70)); }
        disc(256, 30, 9, RGB(90,56,34)); disc(256, 30, 7, RGB(246,238,216)); rect(256, 25, 1, 6, RGB(20,20,20)); rect(256, 30, 5, 1, RGB(20,20,20));
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) rect(204 + i * 8, 146 + j * 5, 4, 3, RGB(230,200,120));
        glow(224, 156, 40);
        if (g.house_up > 1) { rect(34, 70, 44, 26, RGB(180,184,196)); disc(46, 80, 5, RGB(40,40,48)); disc(64, 80, 5, RGB(40,40,48)); rect(34, 98, 44, 18, RGB(150,100,56)); disc(56, 104, 5, RGB(228,80,36)); }
        rect(190, 20, 30, 26, RGB(90, 56, 34)); rect(193, 23, 24, 20, g.winter ? RGB(200, 220, 245) : RGB(140, 210, 240));
        glow(308, 62, 46); glow(204, 40, 30);
        rect(196, 140, 48, 30, RGB(80, 120, 170)); rect(200, 144, 40, 22, RGB(120, 165, 205));
    } else if (g.scene == LAKE) {
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (map[y][x] == WATER) disc(x * TS + 8, y * TS + 8, 13, g.winter ? RGB(150,200,236) : y > 5 && y < 12 && x > 13 && x < 23 ? RGB(34,92,176) : RGB(52,126,208));
        for (int x = 6 * TS; x < 13 * TS; x += TS) { rect(x, 8 * TS, 16, 16, RGB(150,100,60)); rect(x, 8 * TS, 16, 2, RGB(196,140,86)); rect(x, 9 * TS - 2, 16, 2, RGB(96,60,36)); rect(x + 7, 8 * TS, 1, 16, RGB(96,60,36)); }
        for (int i = 0; i < 10; i++) { /* fish shadows, each species its own size */
            int k = i % 5, a = (tick * (k + 2) / 4 + i * 97) % 240, way = a < 120 ? 1 : -1, fx = 215 + (a < 120 ? a : 240 - a), fy = 82 + i * 13;
            if (map[fy / TS][fx / TS] != WATER) continue;
            static const unsigned int col[5] = { RGB(20,70,130), RGB(70,60,90), RGB(30,80,70), RGB(20,30,60), RGB(250,200,60) };
            disc(fx, fy, 2 + k / 2, col[k]); rect(fx - way * (4 + k), fy - 2, 3, 5, col[k]);
        }
        for (int i = 0; i < 16; i++) { int wx = 130 + i * 53 % 270, wy = 70 + i * 31 % 140; if ((tick / 8 + i) % 5 == 0 && map[wy / TS][wx / TS] == WATER) rect(wx, wy, 8, 1, RGB(200,230,255)); }
    } else if (g.scene == FOREST) {
        shade(68, 80, 36, 5); disc(64, 52, 28, RGB(78,70,80)); disc(46, 62, 16, RGB(104,96,104)); disc(82, 62, 16, RGB(104,96,104)); disc(62, 42, 16, RGB(128,120,128)); rect(52, 54, 24, 26, RGB(24,18,26)); disc(64, 55, 11, RGB(24,18,26)); rect(48, 48, 32, 4, RGB(160,108,60));
        if (g.mins >= 1140) for (int i = 0; i < 3; i++) if (whp[i] > 0) {
            int x = wx_[i], y = wy_[i], w = g.x > x ? 1 : -1, st = (tick / 6 + i) & 1;
            shade(x + 8, y + 14, 11, 3);
            for (int k = 0; k < 4; k++) rect(x + 1 + k * 4, y + 10, 2, 5 - ((k + st) & 1), RGB(50,50,62));
            disc(x + 5, y + 8, 5, RGB(96,96,112)); disc(x + 10, y + 8, 5, RGB(96,96,112)); disc(x + 8 + w * 8, y + 5, 4, RGB(116,116,132));
            rect(x + 8 + w * 7 - 1, y - 1, 2, 3, RGB(96,96,112)); rect(x + 8 + w * 10, y + 4, 2, 2, RGB(255,60,50)); rect(x + 8 - w * 11, y + 4, 4, 3, RGB(96,96,112));
        }
    } else if (g.scene == VILLAGE) {
        building(3 * TS, 2); building(11 * TS, 2); building(21 * TS, 2);
        shade(242, 192, 22, 6); disc(240, 180, 16, RGB(120,116,126)); disc(240, 178, 12, RGB(40,80,140));
        rect(222, 148, 4, 34, RGB(110,70,40)); rect(254, 148, 4, 34, RGB(110,70,40)); for (int j = 0; j < 10; j++) rect(230 - j * 2, 142 + j, 20 + j * 4, 1, RGB(150,62,48)); rect(239, 152, 1, 18, RGB(200,190,160)); rect(235, 168, 9, 7, RGB(150,100,60));
        for (int i = 0; i < 3; i++) { int hx = 40 + i * 34, hy = 196 + (i & 1) * 8; shade(hx + 2, hy + 9, 15, 4); disc(hx, hy, 11, RGB(178,130,44)); disc(hx, hy - 1, 9, RGB(226,184,78)); for (int k = -6; k < 8; k += 4) rect(hx + k, hy - 6, 1, 11, RGB(188,146,52)); }
        for (int x = 296; x < 440; x += 16) { rect(x, 196, 3, 14, RGB(150,100,60)); rect(x, 199, 16, 2, RGB(184,130,80)); rect(x, 205, 16, 2, RGB(184,130,80)); }
        for (int i = 0; i < 9; i++) { int fx = 24 + i * 9 + (i > 4) * 370, fy = 100 + (i & 1) * 4; rect(fx + 1, fy, 2, 14, RGB(70,130,50)); disc(fx + 2, fy - 2, 4, RGB(250,196,40)); disc(fx + 2, fy - 2, 2, RGB(120,70,30)); }
        for (int i = 0; i < 3; i++) {
            int a = (tick / 6 + i * 50) % 80, x = 310 + i * 38 + (a < 40 ? a : 80 - a) / 2, y = 150 + i % 2 * 26, way = a < 40 ? 1 : -1;
            shade(x + 8, y + 14, 10, 3); rect(x + 3, y + 9, 2, 6, RGB(60,44,44)); rect(x + 11, y + 9, 2, 6, RGB(60,44,44));
            disc(x + 5, y + 6, 6, RGB(236,232,222)); disc(x + 11, y + 6, 6, RGB(236,232,222)); disc(x + 8, y + 3, 5, RGB(252,250,244));
            disc(x + 8 + way * 9, y + 4, 4, RGB(74,56,56)); rect(x + 8 + way * 10, y + 2, 1, 1, RGB(255,255,255));
        }
        person(folk[0].x, folk[0].y, RGB(120,100,70), RGB(210,210,214), 0, -1, 0, 1);
        person(folk[1].x, folk[1].y, RGB(150,60,90), RGB(190,190,196), 1, -1, 0, 1);
        person(folk[2].x, folk[2].y, RGB(70,140,190), RGB(70,44,30), 1, (tick / 12) & 3, 0, 1);
    } else {
        building(5 * TS, 1);
        building(21 * TS, 0);
        building(10 * TS, 2); building(16 * TS, 3);
        bush(70, 78, 1); bush(154, 78, 0); bush(324, 78, 3); bush(410, 78, 2);
        if (g.winter) {
            rect(236, 178, 8, 12, RGB(110, 72, 42));
            for (int l = 0; l < 4; l++) for (int j = 0; j < 14; j++) rect(240 - j - l * 3, 124 + l * 13 + j, (j + l * 3) * 2 + 1, 1, l & 1 ? RGB(34, 120, 64) : RGB(26, 100, 54));
            static const unsigned int lamp[3] = { RGB(255, 60, 60), RGB(255, 220, 50), RGB(70, 170, 255) };
            for (int i = 0; i < 16; i++) disc(240 + ((i * 13) % 25) - 12, 136 + i * 3, 2, lamp[(i + tick / 15) % 3]);
            disc(240, 122, 4, RGB(255, 236, 80));
        } else {
            disc(240, 176, 17, RGB(150, 150, 165)); disc(240, 176, 13, RGB(60, 140, 220)); rect(238, 162, 4, 14, RGB(170, 170, 180));
            for (int i = 0; i < 6; i++) { int a = (tick + i * 7) % 20; rect(240 + (i - 3) * a / 4, 162 - a + a * a / 16, 2, 2, RGB(190, 230, 255)); }
        }
        for (int i = 0; i < 4; i++) {
            int lx = i & 1 ? 326 : 148, ly = i & 2 ? 208 : 100;
            shade(lx + 2, ly + 1, 7, 2); rect(lx, ly - 26, 3, 27, RGB(56,52,66)); rect(lx - 3, ly - 33, 9, 8, RGB(56,52,66));
            rect(lx - 1, ly - 31, 5, 5, (tick / 20 + i) % 5 ? RGB(255,222,110) : RGB(255,244,180));
        }
        musician(280, 169);
        for (int i = 0; i < 4; i++) glow(i & 1 ? 327 : 149, (i & 2 ? 208 : 100) - 29, 17);
        for (int i = 0; i < 8; i++) {
            int d = ((tick / 90 + i) & 3);
            shade(npc[i].x + 8, npc[i].y + 17, 7, 3);
            if (talk == i) { person(npc[i].x, npc[i].y, npc[i].shirt, npc[i].hair, npc[i].girl, -1, 0, 1); continue; }
            person(npc[i].x, npc[i].y, npc[i].shirt, npc[i].hair, npc[i].girl, d & 1 ? -1 : (tick / 9) & 3, d == 0 ? 1 : d == 2 ? -1 : 0, 1);
        }
    }
    if (!g.winter && OUT) for (int i = 0; i < 5; i++) {
        int bx = (i * 97 + tick / 2) % 470, by = 60 + i * 33 + ((tick / 10 + i) & 3) * 2, w = 1 + ((tick / 6 + i) & 1) * 2;
        rect(bx - w, by, w, 3, RGB(255, 170, 60)); rect(bx + 1, by, w, 3, RGB(255, 170, 60)); rect(bx, by, 1, 3, RGB(40, 30, 30));
    }
    {
        static const char *to[7][2] = { { "FOREST", "TOWN" }, { 0, 0 }, { "FARM", "VILLAGE" }, { 0, 0 }, { "TOWN", "LAKE" }, { 0, "FARM" }, { "VILLAGE", 0 } };
        for (int d = 0; d < 2; d++) {
            const char *n = to[g.scene][d];
            if (!n) continue;
            int w = strlen(n) * 8 + 16, x = d ? 462 - w : 18, y = 80;
            rect(x + w / 2 - 2, y + 14, 4, 14, RGB(96, 60, 36)); rect(x - 1, y - 1, w + 2, 18, RGB(70, 40, 26)); rect(x, y, w, 16, RGB(232, 190, 120));
            text(x + (d ? 2 : 14), y + 3, n, RGB(70, 40, 26));
            for (int k = 0; k < 5; k++) rect(d ? x + w - 3 - k : x + 2 + k, y + 7 - k, 1, k * 2 + 1, RGB(170, 50, 40));
        }
    }
    player();
    if (coop && mate_age < 120 && mate.scene == g.scene) {
        person(mate.x, mate.y, RGB(220, 60, 60), RGB(110, 70, 40), 0, mate.moving ? (tick / 5) & 3 : -1, mate.dx, mate.dy);
        text(mate.x - 4, mate.y - 18, "P2", RGB(255, 255, 255));
    }
    if (OUT && !g.rain && g.mins < 1080)
        for (int i = 0; i < 3; i++) { int x = (i * 230 + tick / 3) % 640 - 80, y = 50 + i * 77; shade(x, y, 40, 14); }
    if (OUT && !g.winter && g.mins >= 1140)
        for (int i = 0; i < 12; i++) if ((tick / 14 + i) & 3) glow((i * 89 + tick / 4) % 480, 40 + (i * 53) % 200 + ((tick / 20 + i) & 3), 4);
    if (OUT) for (int i = 0; i < 9; i++) if (!g.winter) {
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
    if (fly) {
        int tx, ty; target(&tx, &ty);
        int bx = tx * TS + 8, by = ty * TS + 8, t = 45 - fly;
        int x = bx + (g.x + 8 - bx) * t / 45, y = by + (g.y - 4 - by) * t / 45 - 46 * 4 * t * (45 - t) / (45 * 45);
        int way = bx > g.x + 8 ? 1 : -1, flip = (t / 5) & 1 ? 2 : -2;
        if (t < 16) for (int i = -3; i <= 3; i++) rect(bx + i * t / 2, by - t + t * t / 12 + abs(i), 2, 2, RGB(190, 230, 255));
        disc(x, y, 5, RGB(34, 60, 100)); disc(x, y, 4, RGB(90, 160, 220)); rect(x - 2, y + 1, 5, 2, RGB(220, 235, 245));
        for (int i = 0; i < 5; i++) rect(x + way * (5 + i), y - i + flip * i / 4, 1, i * 2 + 1, RGB(60, 120, 190));
        rect(x - way * 2 - 1, y - 2, 2, 2, RGB(20, 20, 40));
        if (t > 34) for (int i = 0; i < 6; i++) rect(x - 12 + i * 5, y - 10 + ((i * 7 + tick) % 9), 2, 2, RGB(255, 235, 110));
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
    int night = g.scene == HOME ? 0 : g.mins < 1080 ? 0 : (g.mins - 1080) / 2;
    night = night > 128 ? 128 : night;
    int rainy = g.rain && OUT;
    int kr = 256 - night - rainy * 40, kg = 256 - night * 7 / 8 - rainy * 30, kb = 256 - night / 3 - rainy * 8;
    for (int y = 0; y < 272; y += 2) {
        unsigned int *d = fb + y * 512, *src = world + (cy + y / 2) * 512 + cx;
        for (int x = 0; x < 240; x++) {
            unsigned int c = src[x];
            int R = lut[0][c & 255] * kr >> 8, G = lut[1][(c >> 8) & 255] * kg >> 8, B = lut[2][(c >> 16) & 255] * kb >> 8;
            unsigned int o = RGB(R, G, B);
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
    if (rainy) for (int i = 0; i < 90; i++) {
        int x = (i * 67 + 480 - tick * 3 % 480) % 480, y = (i * 41 + tick * 9) % 270;
        for (int k = 0; k < 7; k += 2) rect(x - k / 2, y + k, 1, 2, RGB(180, 205, 245));
    }
    if (g.winter && OUT) for (int i = 0; i < 70; i++)
        rect((i * 71 + tick / 3 + ((tick / 20 + i) & 3)) % 480, (i * 43 + tick * (1 + i % 2) / 2) % 272, 2, 2, RGB(255, 255, 255));
}

static void panel(const char *title) {
    rect(96, 56, 288, 168, RGB(90, 56, 34));
    rect(100, 60, 280, 160, RGB(232, 196, 132));
    text(116, 72, title, RGB(120, 40, 30));
}

static const char *const art[21][10] = {
 { "..aaaaa...", ".aAAAAAa..", ".aa...bAa.", "......bBaa", ".....bB.aa", "....bB....", "...bB.....", "..bB......", ".bB.......", "bB........" },
 { "..........", "...aaaa...", "..a....a..", ".uuuuuu..a", "auUUuuu.aa", "a.uUuuuaa.", "a.uUuuuu..", ".auUuuuu..", "..uuuuuu..", ".........." },
 { "...bbbb...", "....yy....", "...nnnn...", "..nnnnnn..", ".nnnwwnnn.", ".nnwggwnn.", ".nnwGgwnn.", ".nnnwwnnn.", ".NnnnnnnN.", "..NNNNNN.." },
 { "....s.....", "..s.s.s...", "..s.s.s...", "..s.s.s.s.", "..s.s.s.s.", "s.sssssss.", "ssssssssS.", ".sssssssS.", "..ssssSS..", "..SSSSS..." },
 { ".........B", "........Bz", "......bB.z", ".....bB..z", "....bB...z", "...bB....z", "..bB.....z", ".rB.....ZZ", "rbr.....rr", "bb......ww" },
 { "....g.....", ".....gGG..", "..rr.g.r..", ".rRRrgrrr.", "rRwRrrrrrr", "rRRrrrrrrr", "rrrrrrrrrr", ".rrrrrrrr.", ".rrrrrrrr.", "..rr..rr.." },
 { "..........", "....uu....", "..uUUUu..u", ".uUUUUUuuu", "uwkUUUUUUu", "uwwUUUUuuu", ".uwwwwuu.u", "..uwwwu...", "....uu....", ".........." },
 { "....pp....", "...pwwp...", "..pwwppp..", "..pwpppp..", ".ppwppppp.", ".pppppppp.", ".pppppppn.", ".ppppppnn.", "..pppnnn..", "...nnnn..." },
 { "..........", "....ZZ....", "..ZZZZzz..", ".ZZwZzzzz.", ".ZwZzzzzz.", "ZZZzzzzzzz", "Zzzzzkzzzz", ".zzzzzkzz.", "..kkkkkk..", ".........." },
 { "..........", "....ZZ....", "..ZyYZzz..", ".ZyyyzzzZ.", ".ZZzzzyYz.", "ZZzzzzyyzz", "ZzyYzzzzzz", ".zyyzzzzz.", "..kkkkkk..", ".........." },
 { "...uuuu...", "...uUUu...", "...zwwz...", "..zwwwwz..", ".zwwwwwwz.", ".wuuuuuuw.", ".wuUwwUuw.", ".wuuuuuuw.", ".zwwwwwwz.", "..zzzzzz.." },
 { "..........", "..........", ".......yy.", ".....yyYY.", "...yyYYYY.", ".yyYYYYYY.", "myyyyyyyyy", "mymyyymyyy", "myyyymyyyy", "mmmmmmmmmm" },
 { "..aaaa....", ".aAAAAa...", "aAAAAbaa..", "aAAabBaa..", ".aaabB....", "....bB....", "...bB.....", "..bB......", ".bB.......", "bB........" },
 { "......g...", "....gg....", "...g..g...", "..kk..g...", ".kUUk.kk..", ".kUkkkUUk.", "..kkkUkkk.", ".kUUkkkk..", ".kUkkk....", "..kkk....." },
 { "..........", "..bbbbbbb.", ".bBBBBBBpp", "bbbbbbbpbp", ".NNNNNNNpp", "..bbbbbbb.", ".bBBBBBBpp", "bbbbbbbpbp", ".NNNNNNNpp", ".........." },
 { "..b....b..", ".bBb..bBb.", ".bBb..bBb.", "bbBbbbbBbb", ".BBb..BBb.", ".bBb..bBb.", "bbBbbbbBbb", ".bBb..bBb.", ".bBb..bBb.", ".NNN..NNN." },
 { "..U....U..", "U...UU...U", "..U....U..", "..yyyyyy..", "....aa....", "....aa....", "..aAAAAa..", ".aAAAAAAa.", ".aaaaaaaa.", "..zzzzzz.." },
 { "..........", ".bbbbbbbb.", "bBBBBBBBBb", "bBBBBBBBBb", "kkkkyykkkk", "bbbbyybbbb", "bBBBBBBBBb", "bBBBBBBBBb", "bNNNNNNNNb", ".bbbbbbbb." },
 { "...yyyy...", ".yyyyyyyy.", "...pkpk...", "...pppp...", "bbrrrrrrbb", "y..rrrr..y", "...rrrr...", "....bb....", "....bb....", "....bb...." },
 { "........aA", "........AA", ".......aAa", "......aAa.", ".....aAa..", ".b..aAa...", "..baAa....", "..bba.....", ".BBbb.....", "BB..b....." },
 { "....gg....", "..gGGGGg..", ".gGGgGGGg.", ".gGGGGgGg.", "..ggGGgg..", "....bb....", "....bb....", "..NNbbNN..", "..NNNNNN..", "...NNNN..." } };

static void icon(int x, int y, int it) {
    int n = it == SEED ? g.seeds : it == FRUIT ? g.fruit : it == FISH ? g.fish : it == EGG ? g.eggs : it == STONE ? g.stone : it == IORE ? g.ore : it == MILK ? g.milk : it == CHEESE ? g.cheese : it == BERRY ? g.berries : it == WOOD ? g.wood : it == IFENCE ? g.fence : it == ISPRINK ? g.sprink : it == ICHEST ? g.chests : it == ISCARE ? g.scare : it == ISAPL ? g.sapl : -1;
    if (!it || !n) return;
    {
        const char *const *p = art[it - 1];
        int gold = (it == HOE && g.up_hoe) || (it == CAN && g.up_can) || (it == ROD && g.up_rod);
        for (int pass = 0; pass < 2; pass++)
            for (int r = 0; r < 10; r++)
                for (int i = 0; i < 10; i++) {
                    char c = p[r][i];
                    if (c == '.') continue;
                    if (!pass) { rect(x + i * 2 - 1, y + r * 2 - 1, 4, 4, RGB(34, 24, 28)); continue; }
                    static const char keys[] = "aAbBrRgGuUyYsSwnNpkzZm";
                    static const unsigned int pal[] = { RGB(160,168,186), RGB(228,234,244), RGB(112,70,40), RGB(178,120,66), RGB(214,52,42), RGB(250,110,70),
                        RGB(52,140,52), RGB(120,204,70), RGB(62,120,206), RGB(130,190,246), RGB(236,178,36), RGB(255,230,100), RGB(248,200,160), RGB(212,150,116),
                        RGB(252,252,248), RGB(206,164,108), RGB(160,116,72), RGB(244,224,190), RGB(40,36,48), RGB(126,124,140), RGB(184,182,196), RGB(206,126,30) };
                    const char *k = strchr(keys, c);
                    unsigned int col = k ? pal[k - keys] : RGB(255, 0, 255);
                    if (gold && (c == 'a' || c == 'A' || c == 'u' || c == 'U')) col = c == 'a' || c == 'u' ? RGB(236,178,36) : RGB(255,236,130);
                    rect(x + i * 2, y + r * 2, 2, 2, col);
                }
    }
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

static void bigtext(int x, int y, const char *s, int k, unsigned int c) {
    for (; *s; s++, x += 4 * k) {
        if (*s < 'A' || *s > 'Z') continue;
        if (*s == 'M') { /* a 3-pixel M reads like an H, so this one is 5 wide */
            static const unsigned char m[5] = { 17, 27, 21, 17, 17 };
            for (int r = 0; r < 5; r++) for (int i = 0; i < 5; i++) if (m[r] & (16 >> i)) rect(x + i * k, y + r * k, k, k, c);
            x += 2 * k; continue;
        }
        for (int r = 0; r < 5; r++)
            for (int i = 0; i < 3; i++)
                if (AZ[*s - 'A'] & (1 << ((4 - r) * 3 + 2 - i))) rect(x + i * k, y + r * k, k, k, c);
    }
}

static void title_screen(void) {
    for (int y = 0; y < 200; y++) { /* sunset sky */
        int t = y * 256 / 200;
        rect(0, y, 480, 1, RGB(48 + t * 207 / 256, 40 + t * 140 / 256, 110 - t * 20 / 256));
    }
    for (int i = 0; i < 40; i++)
        if ((tick / 20 + i) % 7) rect((i * 97 + 13) % 480, (i * 37) % 70, 2, 2, RGB(255, 250, 220));
    disc(372, 138, 34, RGB(255, 170, 80)); disc(372, 138, 27, RGB(255, 214, 110)); disc(372, 138, 19, RGB(255, 244, 180));
    for (int i = 0; i < 4; i++) {
        int x = (i * 150 + tick / (3 + i % 2)) % 620 - 70, y = 52 + i * 23 % 60;
        unsigned int c = RGB(252, 190, 160), h = RGB(255, 222, 196);
        disc(x, y, 9, c); disc(x + 15, y - 5, 13, c); disc(x + 32, y, 10, c); rect(x, y, 32, 10, c); disc(x + 14, y - 8, 7, h);
    }
    for (int x = 0; x < 480; x += 2) { /* three layers of hills */
        int a = 150 + ((x % 200) - 100) * ((x % 200) - 100) / 420, b = 172 + (((x + 90) % 260) - 130) * (((x + 90) % 260) - 130) / 560, c = 208 + (((x + 40) % 320) - 160) * (((x + 40) % 320) - 160) / 1200;
        rect(x, a, 2, 272 - a, RGB(98, 92, 122)); rect(x, b, 2, 272 - b, RGB(62, 112, 78)); rect(x, c, 2, 272 - c, RGB(46, 138, 62)); rect(x, c, 2, 3, RGB(130, 196, 82));
    }
    /* farmhouse with lit windows */
    rect(356, 168, 70, 46, RGB(70, 40, 36)); rect(360, 172, 62, 42, RGB(168, 108, 76));
    for (int j = 0; j < 24; j++) rect(391 - 14 - j, 145 + j, 28 + j * 2, 1, j % 5 == 4 ? RGB(110, 34, 36) : RGB(160, 52, 48));
    rect(384, 190, 15, 24, RGB(80, 46, 34));
    for (int i = 0; i < 2; i++) { rect(366 + i * 38, 180, 13, 13, RGB(70, 40, 36)); rect(368 + i * 38, 182, 9, 9, RGB(255, 224, 120)); }
    for (int i = 0; i < 3; i++) { int a = (tick / 2 + i * 14) % 42; disc(412 + a / 4, 144 - a / 2, 2 + a / 12, RGB(220, 200, 210)); }
    rect(403, 146, 9, 14, RGB(90, 52, 50));
    tree(30, 204, 1); tree(58, 218, 3); tree(446, 206, 2); tree(322, 196, 6);
    for (int x = 90; x < 320; x += 22) { rect(x, 240, 5, 22, RGB(150, 100, 60)); rect(x, 244, 22, 3, RGB(176, 122, 74)); rect(x, 253, 22, 3, RGB(176, 122, 74)); }
    for (int i = 0; i < 26; i++) { int x = (i * 53) % 476, y = 232 + (i * 29) % 36; rect(x + 1, y, 1, 5, RGB(40, 100, 50)); disc(x + 1, y, 2, i % 3 ? (i % 3 == 1 ? RGB(255, 220, 90) : RGB(240, 120, 170)) : RGB(250, 250, 250)); }
    person(62, 226, RGB(60, 96, 204), RGB(232, 188, 72), 0, -1, 0, 1);
    for (int i = 0; i < 14; i++) /* fireflies */
        rect((i * 71 + tick / 2 + ((tick / 16 + i) & 3) * 2) % 480, 176 + (i * 41) % 80 + ((tick / 24 + i) & 1) * 3, 2, 2, (tick / 12 + i) & 3 ? RGB(255, 236, 130) : RGB(255, 255, 220));
    /* logo */
    int bob = (tick / 30) & 1;
    bigtext(82, 18 + bob, "MY LITTLE", 6, RGB(70, 30, 36)); bigtext(78, 14 + bob, "MY LITTLE", 6, RGB(255, 244, 214));
    bigtext(156, 56 + bob, "FARM", 10, RGB(70, 30, 36)); bigtext(151, 51 + bob, "FARM", 10, RGB(255, 196, 60));
    static const char *m[5] = { "CONTINUE", "NEW GAME", "SETTINGS", "WITH FRIEND", "EXIT" };
    static const char *fr[4] = { "HOST FARM", "JOIN FRIEND", "PLAY ALONE", "BACK" };
    char mt[32];
    snprintf(mt, sizeof mt, "%s", tname[MTRACK]);
    const char *st[4] = { g.winter ? "SEASON  WINTER" : "SEASON  AUTO", g.mute ? "SOUND   OFF" : "SOUND   ON", mt, "BACK" };
    int n = cover ? 0 : screen_id == MENU ? 5 : 4;
    for (int i = 0; i < n; i++) {
        int y = 118 + i * 28, on = i == sel;
        rect(168, y - 2, 144, 25, RGB(70, 40, 26));
        rect(170, y, 140, 21, on ? RGB(255, 214, 100) : RGB(204, 146, 86));
        rect(170, y, 140, 3, on ? RGB(255, 240, 170) : RGB(232, 180, 112)); rect(170, y + 18, 140, 3, RGB(150, 96, 56));
        const char *t = screen_id == MENU ? m[i] : screen_id == FRIEND ? fr[i] : st[i];
        text(240 - (int)strlen(t) * 4, y + 6, t, RGB(60, 30, 20));
        if (on) { int w = (tick / 10) & 1; for (int k = 0; k < 6; k++) { rect(152 + w + k, y + 5 + k, 1, 12 - k * 2, RGB(255, 255, 255)); rect(327 - w - k, y + 5 + k, 1, 12 - k * 2, RGB(255, 255, 255)); } }
    }
    if (!cover) text(4, 262, "V34", RGB(255, 255, 255));
}

static void draw(void) {
    static const char *names[22] = { "", "HOE", "WATER", "SEEDS", "HAND", "ROD", "FRUIT", "FISH", "EGGS", "STONE", "ORE", "MILK", "CHEESE", "AXE", "BERRY", "WOOD", "FENCE", "SPRINKLER", "CHEST", "SCARECROW", "SWORD", "TREE" };
    static const char *items[7] = { "BUY 1 SEED    10", "BUY 5 SEEDS   50", "SELL FRUIT    30", "SELL FISH     20", "SELL GOODS", "BUY TREE      60", "EXIT" };
    char s[64];
    unsigned int ink = RGB(60, 36, 24);
    if (fade) {
        rect(0, 0, 480, 272, RGB(0, 0, 0));
        text(224, 132, place[g.scene], RGB(255, 255, 255));
        if (g.scene == MINE) { char lv[24]; snprintf(lv, sizeof lv, "LEVEL %d", level); text(212, 152, lv, RGB(255, 220, 120)); }
        return;
    }
    if (screen_id == MENU || screen_id == SETTINGS || screen_id == FRIEND) { title_screen(); return; }
    scene();
    if (g.scene == MINE && screen_id == PLAY) {
        char lv[40];
        snprintf(lv, sizeof lv, "LEVEL %d   BEST %d", level, g.best);
        rect(4, 20, (int)strlen(lv) * 8 + 8, 16, RGB(40, 28, 24)); text(8, 23, lv, RGB(255, 220, 120));
        text(8, 40, "LADDER AT THE TOP  PRESS X", RGB(255, 255, 255));
    }
    if (fishing == 3) {
        int x = 392, y = 36, h = 180;
        rect(x - 4, y - 4, 52, h + 8, RGB(56, 34, 30)); rect(x - 2, y - 2, 48, h + 4, RGB(214, 160, 90));
        rect(x, y, 28, h, RGB(40, 90, 160));
        for (int j = 0; j < h; j += 12) rect(x, y + (j + tick / 3) % h, 28, 1, RGB(60, 120, 190));
        int top = y + h - (bar + BAR) * h / 1000, len = BAR * h / 1000, in = fpos >= bar && fpos <= bar + BAR;
        rect(x + 2, top, 24, len, in ? RGB(120, 220, 60) : RGB(84, 150, 52));
        rect(x + 4, top + 2, 4, len - 4, RGB(190, 250, 130));
        int fy = y + h - fpos * h / 1000 + (in ? (tick / 3) % 3 - 1 : 0);
        disc(x + 12, fy, 6, RGB(20, 40, 70)); disc(x + 12, fy, 5, RGB(250, 160, 60));
        rect(x + 17, fy - 5, 5, 11, RGB(220, 110, 40)); rect(x + 9, fy - 2, 2, 2, RGB(20, 20, 40));
        rect(x + 32, y, 10, h, RGB(90, 56, 34));
        int p = prog * h / 240;
        rect(x + 33, y + h - p, 8, p, prog < 60 ? RGB(230, 70, 50) : prog < 150 ? RGB(250, 200, 50) : RGB(100, 220, 70));
        text(x - 8, y + h + 10, "HOLD X", RGB(255, 255, 255));
    }
    rect(0, 0, 480, 16, RGB(40, 28, 24));
    snprintf(s, sizeof s, "DAY %d  GOLD %d  SEEDS %d  EN %d", g.day, g.money, g.seeds, g.energy);
    text(4, 3, s, RGB(255, 230, 150));
    snprintf(s, sizeof s, "%02d %02d", g.mins / 60 % 24, g.mins % 60 / 10 * 10);
    text(324, 3, s, RGB(190, 230, 255)); rect(341, 6, 2, 2, RGB(190, 230, 255)); rect(341, 10, 2, 2, RGB(190, 230, 255));
    text(456, 3, "V34", RGB(150, 220, 255));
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
        text(134, 78, "INVENTORY", RGB(60, 60, 60)); text(270, 78, sname[season()], RGB(150, 60, 40));
        for (int k = 9; k < 36; k++) slot(132 + k % 9 * 24, 92 + (k / 9 - 1) * 24, k, k == cur);
        for (int k = 0; k < 9; k++) slot(132 + k * 24, 170, k, k == cur);
        text(134, 202, "X MOVE     O CLOSE", RGB(60, 60, 60));
    } else if (screen_id == CRAFT) {
        static const char *rc[11] = { "CHEESE      2 MILK", "OMELET      EGG MILK", "HOE PLUS    10 STONE", "CAN PLUS    10 STONE 2 ORE", "ROD PLUS    5 ORE",
            "FENCE       2 WOOD", "CHEST       20 WOOD", "SPRINKLER   5 WOOD 2 ORE", "SCARECROW   10 WOOD", "BIG HOUSE   60 WOOD 20 STONE 500 GOLD", "EXIT" };
        rect(76, 20, 328, 244, RGB(90, 56, 34)); rect(80, 24, 320, 236, RGB(232, 196, 132));
        text(96, 30, "WORKSHOP", RGB(120, 40, 30)); snprintf(s, sizeof s, "WOOD %d", g.wood); text(300, 30, s, ink);
        for (int i = 0; i < 11; i++) {
            if (i == sel) rect(88, 46 + i * 19, 304, 17, RGB(255, 236, 170));
            text(100, 50 + i * 19, rc[i], ink);
        }
    } else if (screen_id == HOUSEUP) {
        panel("HOUSE UPGRADE");
        snprintf(s, sizeof s, "LEVEL %d OF 2", g.house_up); text(132, 100, s, ink);
        if (g.house_up < 2) { snprintf(s, sizeof s, "WOOD %d OF %d", g.wood, g.house_up ? 150 : 60); text(132, 124, s, ink); snprintf(s, sizeof s, "GOLD %d OF %d", g.money, g.house_up ? 1000 : 500); text(132, 144, s, ink); text(132, 168, g.house_up ? "ADDS A KITCHEN" : "ADDS A ROOM", ink); }
        text(116, 204, "X UPGRADE   O CLOSE", ink);
    } else if (screen_id == STORAGE) {
        panel("CHEST");
        for (int i = 0; i < 2; i++) { if (i == sel) rect(108, 92 + i * 20, 264, 18, RGB(255, 236, 170)); text(132, 96 + i * 20, i ? "TAKE EVERYTHING" : "PUT ALL GOODS IN", ink); }
        static const char *nm[9] = { "FRUIT", "FISH", "EGG", "STONE", "ORE", "MILK", "CHEESE", "BERRY", "WOOD" };
        for (int i = 0; i < 9; i++) { snprintf(s, sizeof s, "%s %d", nm[i], g.store[i]); text(116 + i % 3 * 90, 144 + i / 3 * 18, s, ink); }
        text(116, 204, "X CHOOSE   O CLOSE", ink);
    } else if (screen_id == STORE) {
        panel("SEED SHOP");
        for (int i = 0; i < 7; i++) {
            if (i == sel) rect(108, 86 + i * 17, 264, 18, RGB(255, 236, 170));
            text(132, 90 + i * 17, items[i], ink);
        }
        rect(116, 92 + sel * 17, 6, 6, RGB(180, 60, 50));
        text(116, 200, "X BUY OR SELL   O CLOSE", ink);
    }
    if (talk >= 0) {
        rect(20, 172, 440, 96, RGB(70, 40, 26)); rect(24, 176, 432, 88, RGB(214, 160, 90)); rect(28, 180, 424, 80, RGB(248, 222, 164));
        rect(34, 186, 76, 68, RGB(120, 72, 40)); rect(37, 189, 70, 62, RGB(150, 206, 232));
        for (int r = 0; r < 12; r++) for (int i = 0; i < 14; i++) {
            unsigned int col = colour(body[0][r][i], npc[talk].shirt, npc[talk].hair);
            if (col) rect(37 + i * 5, 191 + r * 5, 5, 5, col);
        }
        if (npc[talk].girl) { rect(42, 215, 10, 36, npc[talk].hair); rect(92, 215, 10, 36, npc[talk].hair); }
        text(124, 190, npc[talk].name, RGB(150, 50, 36));
        for (int i = 0; i < 10; i++) {
            unsigned int c = i < g.hearts[talk] ? RGB(226, 48, 72) : RGB(196, 170, 130);
            int hx = 210 + i * 14;
            disc(hx, 192, 2, c); disc(hx + 4, 192, 2, c); for (int k = 0; k < 4; k++) rect(hx - 1 + k, 194 + k, 7 - k * 2, 1, c);
        }
        if (talk == g.qnpc && !g.qdone) { char q[48]; snprintf(q, sizeof q, "BRING ME %s  100 GOLD", iname(g.qitem)); text(124, 232, q, RGB(30, 100, 60)); }
        rect(124, 204, 312, 1, RGB(190, 140, 80));
        snprintf(s, sizeof s, "%.*s", shown, npc[talk].line[page]);
        text(124, 216, s, ink);
        text(380, 244, (tick / 20) & 1 ? "X NEXT" : "", ink);
        return;
    }
    if (msgt > 0) { msgt--; int my = screen_id == CRAFT ? 0 : 228; rect(0, my, 480, 16, RGB(40, 28, 24)); text(4, my + 3, msg, RGB(255, 255, 255)); }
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
    unsigned int p = 0, q = 0, t = 0, bp = 0, noise_r = 1;
    /* original riff in E minor, one entry per eighth note; 0 = rest */
    static const int lead[32] = { 330,330,0,392, 494,0,440,392, 370,370,0,330, 294,0,247,0, 330,330,0,392, 494,0,587,494, 440,0,392,370, 330,0,0,0 };
    static const int bass[8] = { 82,82,110,98, 82,82,73,62 };
    static const char *const files[6] = { 0, "menu.wav", "teen.wav", "unplugged.wav", "apologies.wav", "lithium.wav" }; /* 22050 Hz, mono, 16 bit */
    FILE *wav = 0;
    int playing = 0;
    for (int b = 0; ; b ^= 1) {
        int want = snd_menu == 1 ? menu_track : snd_menu == 2 ? kurt_track : 0;
        if (want != playing) {
            if (wav) fclose(wav);
            wav = want ? fopen(files[want], "rb") : 0;
            if (wav) fseek(wav, 44, SEEK_SET);
            playing = want;
        }
        if (wav) {
            static short in[256];
            int n = fread(in, 2, 256, wav);
            if (n < 256) { fseek(wav, 44, SEEK_SET); memset(in + n, 0, (256 - n) * 2); }
            for (int i = 0; i < 512; i++) buf[b][i * 2] = buf[b][i * 2 + 1] = snd_mute ? 0 : in[i / 2];
            sceAudioOutputBlocking(ch, PSP_AUDIO_VOLUME_MAX, buf[b]);
            continue;
        }
        for (int i = 0; i < 512; i++, t++) {
            int v;
            q += snd_f * 97391u;
            if (snd_menu == 2) { /* original quiet/loud grunge riff: E5 C5 A5 B5 power chords */
                static const int root[4] = { 165, 131, 110, 123 };
                int step = t / 7000, in = t % 7000, loud = (step / 32) & 1, n = root[(step / 8) % 4];
                p += n * 97391u; bp += (n * 3 / 2) * 97391u;
                v = ((p >> 31) ? 1 : -1) + ((bp >> 31) ? 1 : -1);
                v *= ((step % 8) == 3 || (step % 8) == 6 ? 0 : 1) * (loud ? 1100 - in / 9 : 550 - in / 16);
                noise_r = noise_r * 1103515245u + 12345u;
                if (loud && (step % 4) == 2 && in < 2500) v += ((int)(noise_r >> 20) - 2048) * (2500 - in) / 2500;
            } else if (snd_menu) {
                int step = t / 9000, in = t % 9000;
                p += lead[step % 32] * 97391u; bp += bass[step / 4 % 8] * 97391u;
                v = lead[step % 32] ? ((p >> 30) ? -1 : 1) * (1500 - in / 12) : 0;
                v += ((bp >> 31) ? 1 : -1) * (1300 - in / 10);
                noise_r = noise_r * 1103515245u + 12345u;
                if (in < 2000 && (step & 1) == 0) v += ((int)(noise_r >> 20) - 2048) * ((step & 3) ? 3 : 1) / 2 * (2000 - in) / 2000;
            } else {
                int note = tune[(t / 16000) % 16], env = 16000 - t % 16000;
                p += note * 97391u;
                v = ((p >> 31) ? 1 : -1) * env / 16;
            }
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
    show_item(AXE);
    show_item(SWORD);
    g.map[4][7] = SIGN; open_gap(g.map, 0);
    plant(g.map, 0);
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
        holding = (b & PSP_CTRL_CROSS) != 0;
        old = b;
        int hit = 0, dx = 0, dy = 0;
        for (int i = 0; i < 11; i++) if (down & btn[i]) hit |= 1 << i;
        if ((b & PSP_CTRL_LEFT) || pad.Lx < 60) dx = -1;
        if ((b & PSP_CTRL_RIGHT) || pad.Lx > 196) dx = 1;
        if ((b & PSP_CTRL_UP) || pad.Ly < 60) dy = -1;
        if ((b & PSP_CTRL_DOWN) || pad.Ly > 196) dy = 1;
        update(hit, dx, dy);
        net_tick();
        menu_track = MTRACK; kurt_track = KTRACK;
        if (mate_age < 9999 && ++mate_age == 180) say("FRIEND LOST");
        snd_menu = screen_id == MENU || screen_id == SETTINGS || screen_id == FRIEND ? 1 : g.scene == TOWN && abs(g.x - 276) < 80 && abs(g.y - 176) < 70 ? 2 : 0;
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
    update(K_USE, 0, 0); CHECK(fishing == 3);
    for (int i = 0; i < 90; i++) { holding = fpos > bar + BAR / 2; update(0, 0, 0); }
    shot("bar.ppm");
    while (fishing == 3) { holding = fpos > bar + BAR / 2; update(0, 0, 0); }
    holding = 0; CHECK(fly > 0);
    while (fly > 22) update(0, 0, 0);
    shot("fly.ppm");
    while (fly) update(0, 0, 0);
    CHECK(g.fish == 1 && !fishing);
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
    enter(FARM, hen_x(0, tick) - 14, hen[0][1]); fade = 0; screen_id = PLAY; g.tool = 0; action(); CHECK(g.eggs == 1);
    g.mins = 1300; g.rain = 1; shot("night.ppm"); g.mins = 360; g.rain = 0; shot("day.ppm");
    enter(MINE, 14 * TS + 8, 9 * TS); fade = 0; talk = -1; g.tool = 0; dirx = 0; diry = -1; other[8][15] = ORE; { int o = g.ore; sx[0] = sx[1] = sx[2] = 0; sx[1] = 17 * TS; sy[1] = 7 * TS; action(); CHECK(g.ore == o + 1); }
    shot("mine.ppm");
    enter(TOWN, npc[g.qnpc].x - 18, npc[g.qnpc].y); fade = 0; { int m = g.money; g.fish = 1; g.qitem = FISH; g.qdone = 0; g.tool = 6; g.inv[6] = FISH; action(); CHECK(g.money == m + 100); }
    g.tool = 0; action(); for (int i = 0; i < 50; i++) update(0, 0, 0); shot("talk.ppm"); talk = -1;
    enter(FARM, 24 * TS, 5 * TS); fade = 0; g.mins = 360; msgt = 0; shot("cave.ppm");
    enter(FARM, cow[0][0] - 4, cow[0][1]); fade = 0; talk = -1; screen_id = PLAY; g.tool = 0; { int m = g.milk; action(); CHECK(g.milk == m + 1); }
    g.milk = 2; sel = 0; craft_pick(); CHECK(g.cheese == 1);
    g.stone = 10; sel = 2; craft_pick(); CHECK(g.up_hoe);
    g.day = 15; enter(FARM, 7 * TS, 11 * TS); fade = 0; msgt = 0; for (int i = 0; i < 4; i++) { g.map[11][10 + i] = WET; g.crop[11][10 + i] = 4; g.ctype[11][10 + i] = i % 3; }
    shot("cows.ppm"); screen_id = INVENTORY; cur = 0; g.eggs = g.fish = g.stone = g.ore = g.fruit = 2; g.milk = 1;
    { static const unsigned char all[12] = {1,2,3,4,5,6,7,8,9,10,11,12}; memset(g.inv, 0, 36); memcpy(g.inv, all, 9); memcpy(g.inv + 9, all + 9, 3); } shot("bag.ppm");
    screen_id = CRAFT; sel = 0; shot("craft.ppm"); screen_id = PLAY;
    screen_id = MENU; sel = 0; shot("menu.ppm"); screen_id = PLAY;
    enter(HOME, 14 * TS, 7 * TS); fade = 0; shot("home.ppm");
    g.winter = 1; enter(TOWN, 13 * TS, 9 * TS); fade = 0; tick = 40; shot("town.ppm");
    g.winter = 0; enter(FARM, 7 * TS, 5 * TS); fade = 0; shot("farm.ppm");
    g.x = 29 * TS - 16; g.y = 7 * TS; update(0, 1, 0); update(0, 1, 0); CHECK(g.scene == TOWN);
    for (int i = 0; i < 40000; i++) { rnd = rnd * 75 + 74; update(rnd % 7 ? 0 : (rnd >> 8) & 1023, (int)(rnd % 3) - 1, (int)(rnd / 3 % 3) - 1); if (i % 97 == 0) draw(); }
    save_game(); int m = g.money; g.money = -1; load_game(); CHECK(g.money == m);
    /* cover art for the PSP menu */
    screen_id = MENU; cover = 1; tick = 44; g.winter = 0;
    title_screen();
    { FILE *f = fopen("pic1.ppm", "wb"); fprintf(f, "P6 480 272 255\n"); for (int j = 0; j < 272; j++) for (int i = 0; i < 480; i++) fwrite(&fb[j * 512 + i], 3, 1, f); fclose(f); }
    for (int y = 0; y < 80; y++) rect(0, y, 144, 1, y < 52 ? RGB(60 + y * 3, 48 + y * 2, 116) : RGB(52, 140, 66));
    disc(112, 40, 15, RGB(255, 214, 110)); rect(92, 40, 40, 26, RGB(168, 108, 76)); for (int j = 0; j < 16; j++) rect(108 - j, 24 + j, 8 + j * 2, 1, RGB(160, 52, 48)); rect(106, 50, 10, 16, RGB(80, 46, 34)); rect(96, 46, 7, 7, RGB(255, 224, 120)); rect(121, 46, 7, 7, RGB(255, 224, 120));
    bigtext(8, 8, "MY", 3, RGB(255, 244, 214)); bigtext(8, 27, "LITTLE", 2, RGB(255, 244, 214)); bigtext(8, 58, "FARM", 4, RGB(255, 196, 60));
    { FILE *f = fopen("icon0.ppm", "wb"); fprintf(f, "P6 144 80 255\n"); for (int j = 0; j < 80; j++) for (int i = 0; i < 144; i++) fwrite(&fb[j * 512 + i], 3, 1, f); fclose(f); }
    screen_id = PLAY; enter(TOWN, 17 * TS - 26, 10 * TS); fade = 0; talk = -1; msgt = 0; g.mins = 600; g.rain = 0; shot("musician.ppm");
    enter(TOWN, 28 * TS, 7 * TS); fade = 0; talk = -1; screen_id = PLAY; update(0, 1, 0); update(0, 1, 0); CHECK(g.scene == VILLAGE);
    fade = 0; msgt = 0; g.mins = 600; g.x = 15 * TS; g.y = 9 * TS - 8; shot("village.ppm");
    g.winter = 0; g.energy = 100; memset(g.tree_day, 0, sizeof g.tree_day); memset(g.bush_day, 0, sizeof g.bush_day);
    enter(FARM, 16 * TS, 10 * TS - 12); fade = 0; screen_id = PLAY; talk = -1; plant(g.map, 0);
    g.map[11][16] = TREE; memset(g.inv, 0, 36); g.inv[0] = AXE; g.tool = 0; dirx = 0; diry = 1; shot("wood.ppm");
    { int w = g.wood; action(); action(); action(); CHECK(g.wood == w + 5); }
    g.x = 9 * TS; g.y = 5 * TS - 4; diry = -1; g.map[4][9] = BUSH; { int b = g.berries; action(); CHECK(g.berries == b + 3); }
    msgt = 0; shot("berry.ppm");
    g.wood = 100; g.stone = 30; g.ore = 4; g.money = 900; enter(HOME, 14 * TS + 8, 9 * TS); fade = 0; screen_id = CRAFT;
    for (sel = 5; sel < 9; sel++) craft_pick(); CHECK(g.fence == 1 && g.chests == 1 && g.sprink == 1 && g.scare == 1);
    sel = 0; shot("shop25.ppm"); sel = 9; craft_pick(); CHECK(g.house_up);
    fade = 0; msgt = 0; shot("big.ppm");
    enter(FARM, 7 * TS, 5 * TS); fade = 0; screen_id = PLAY; for (int i = 0; i < 4; i++) g.map[6][8 + i] = FENCE + i;
    msgt = 0; g.mins = 420; shot("yard.ppm");
    save_game(); load_game(); CHECK(g.map[6][8] == FENCE && g.map[7][0] == PATH);
    screen_id = PLAY; talk = -1; g.mins = 1200; g.energy = 100; enter(FOREST, 14 * TS, 7 * TS - 8); fade = 0; wx_[0] = g.x + 20; wy_[0] = g.y; memset(g.inv, 0, 36); g.inv[0] = SWORD; g.tool = 0; msgt = 0; shot("forest.ppm");
    { int m = g.money; action(); CHECK(g.money == m + 30); }
    g.mins = 600; enter(LAKE, 6 * TS, 8 * TS - 12); fade = 0; msgt = 0; shot("lake.ppm");
    level = 1; enter(MINE, (8 + 7) * TS, 4 * TS - 10); fade = 0; dirx = 0; diry = -1; action(); CHECK(level == 2);
    enter(TOWN, 13 * TS, 6 * TS); fade = 0; msgt = 0; shot("town26.ppm");
    for (int i = 0; i < 30000; i++) { rnd = rnd * 75 + 74; update(rnd % 7 ? 0 : (rnd >> 8) & 2047, (int)(rnd % 3) - 1, (int)(rnd / 3 % 3) - 1); if (i % 101 == 0) draw(); }
    { /* host and guest farms stay the same */
        static Game host, guest; static Packet p;
        static unsigned char gs[3][MH][MW];
        new_game(); host = g; guest = g;
        g = guest; coop = 2; shadow_copy(); memcpy(gs, shadow, sizeof gs);
        g.map[9][10] = SOIL; g.crop[9][10] = 1; net_pack(&p); guest = g;
        g = host; coop = 1; net_apply(&p); CHECK(g.map[9][10] == SOIL && g.crop[9][10] == 1);
        g.map[11][12] = WET; g.day = 5; host = g;
        for (int i = 0; i < MH; i++) { g = host; coop = 1; net_pack(&p); g = guest; coop = 2; memcpy(shadow, gs, sizeof gs); shadow[0][9][10] = SOIL; shadow[1][9][10] = 1; net_apply(&p); memcpy(gs, shadow, sizeof gs); gs[0][9][10] = SOIL; guest = g; }
        CHECK(guest.map[11][12] == WET && guest.day == 5 && guest.map[9][10] == SOIL);
    }
    coop = 0; fade = 0; screen_id = MENU; sel = 3; update(K_USE, 0, 0); CHECK(screen_id == FRIEND); shot("friend.ppm"); update(K_USE, 0, 0); CHECK(coop == 1); fade = 0; msgt = 0;
    enter(FARM, 10 * TS, 6 * TS); fade = 0; net_pack(&mate); mate.x += 30; mate.dx = 0; mate.dy = 1; mate_age = 0; shot("coop.ppm"); begin(0); CHECK(coop == 0);
    g.winter = 0; enter(FARM, 24 * TS, 5 * TS); fade = 0; screen_id = PLAY; talk = -1; msgt = 0; g.mins = 600; shot("nocave.ppm");
    level = 1; enter(MINE, 15 * TS, 4 * TS - 10); fade = 0; dirx = 0; diry = -1; for (int i = 2; i <= 4; i++) { g.x = (8 + level * 7 % 14) * TS; g.y = 4 * TS - 10; dirx = 0; diry = -1; action(); CHECK(level == i); fade = 0; }
    g.x = (8 + level * 7 % 14) * TS; g.y = 5 * TS; msgt = 0; shot("levels.ppm");
    coop = 0; cover = 0; g.mtrack = g.ktrack = 0; CHECK(MTRACK == 1 && KTRACK == 3);
    screen_id = SETTINGS; fade = 0; sel = 2; for (int i = 2; i <= 7; i++) { update(K_USE, 0, 0); CHECK(MTRACK == i % 6); }
    shot("set.ppm"); sel = 3; update(K_USE, 0, 0); CHECK(screen_id == MENU);
    screen_id = PLAY; talk = -1; enter(TOWN, 276, 180); fade = 0; for (int i = 0; i < 5; i++) { action(); CHECK(KTRACK == (3 + i) % 5 + 1); }
    { /* cast from the lake pier, in three directions, and catch every species */
      coop = 0; cover = 0; g.winter = 0; new_game(); screen_id = PLAY; talk = -1; g.mins = 600;
      enter(LAKE, 10 * TS, 8 * TS - 12); fade = 0; g.tool = 4; CHECK(g.inv[4] == ROD);
      static const int d[2][2] = { {0,1}, {0,-1} };
      for (int k = 0; k < 2; k++) { fishing = 0; dirx = d[k][0]; diry = d[k][1]; action(); CHECK(fishing == 1); }
      int seen[5] = { 0 }, caught = 0;
      for (int n = 0; n < 200; n++) {
          g.energy = 100; fishing = 0; fly = 0; dirx = 0; diry = 1; action(); CHECK(fishing == 1);
          while (fishing == 1) { fade = 0; update(0, 0, 0); }
          update(K_USE, 0, 0); CHECK(fishing == 3); seen[fkind] = 1;
          while (fishing == 3) { holding = fpos > bar + BAR / 2; update(0, 0, 0); }
          if (fly) { while (fly) update(0, 0, 0); caught++; }
          rnd = rnd * 75 + 74 + n;
      }
      holding = 0;
      printf("species %d%d%d%d%d caught %d\n", seen[0], seen[1], seen[2], seen[3], seen[4], caught);
      CHECK(seen[0] && seen[1] && seen[2] && seen[3] && seen[4] && g.fish == caught && caught > 0);
    }
    puts("OK");
    return 0;
}
#endif
