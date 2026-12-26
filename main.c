/* FARM - невелика ферма для PSP. */
#include <stdio.h>
#include <string.h>
#ifndef PC
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
PSP_MODULE_INFO("FARM", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
#else
#include <stdlib.h>
#endif

#define RGB(r,g,b) (0xFF000000u | ((b)<<16) | ((g)<<8) | (r))
#define TS 16
#define MW 30
#define MH 17
#define MAGIC 0x4641524F
enum { GRASS, SOIL, WET, WATER, HOUSE, SHOP, TREE };
enum { NONE, HOE, CAN, SEED, HAND, ROD, FRUIT, FISH };
#define held() (g.inv[g.tool])
enum { K_USE = 1, K_PREV = 2, K_NEXT = 4, K_INV = 8, K_BACK = 16, K_UP = 32, K_DOWN = 64, K_SAVE = 128, K_LEFT = 256, K_RIGHT = 512 };
enum { PLAY, INVENTORY, STORE };

typedef struct {
    int magic, day, money, seeds, energy, x, y, tool, fruit, fish;
    unsigned char inv[36]; /* slots 0..8 = hotbar */
    unsigned char map[MH][MW], crop[MH][MW]; /* crop: 0 none, 1..4 growth */
} Game;

/* not saved */
static int cur, picked = -1, screen_id, sel, tick, walk, swing, fishing, fish_t, moving;
static unsigned int rnd = 12345;

static Game g;
static unsigned int *fb;
static int dirx = 0, diry = 1;
static char msg[48];
static int msgt;

static void say(const char *s) { snprintf(msg, sizeof msg, "%s", s); msgt = 120; }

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

static void new_game(void) {
    memset(&g, 0, sizeof g);
    g.magic = MAGIC; g.day = 1; g.money = 50; g.seeds = 10; g.energy = 100;
    g.x = 4 * TS; g.y = 5 * TS;
    for (int i = 0; i < 7; i++) g.inv[i] = i + 1;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (x == 0 || x == MW - 1 || y == 1 || y >= MH - 2) g.map[y][x] = TREE;
    for (int y = 2; y < 5; y++) {
        for (int x = 2; x < 6; x++) g.map[y][x] = HOUSE;
        for (int x = 12; x < 16; x++) g.map[y][x] = SHOP;
    }
    for (int y = 10; y < 15; y++) for (int x = 20; x < 27; x++) g.map[y][x] = WATER;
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
    unsigned char *t = &g.map[y][x], *c = &g.crop[y][x];
    if (*t == HOUSE) { sleep_day(); return; }
    if (*t == SHOP) { screen_id = STORE; sel = 0; return; }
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
    swing = 12;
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
    return g.map[py / TS][px / TS] >= WATER;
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
    moving = dx || dy;
    move(dx, dy);
    if (moving) walk++;
    if (hit & K_PREV) g.tool = (g.tool + 8) % 9;
    if (hit & K_NEXT) g.tool = (g.tool + 1) % 9;
    if (hit & K_INV) { screen_id = INVENTORY; cur = g.tool; return; }
    if (hit & K_USE) action();
    if (hit & K_SAVE) save_game();
}

static void draw_tile(int x, int y) {
    int px = x * TS, py = y * TS, t = g.map[y][x], c = g.crop[y][x];
    int h = (x * 37 + y * 91) % 23;
    rect(px, py, TS, TS, (x + y) & 1 ? RGB(94, 170, 72) : RGB(100, 178, 76));
    rect(px + h % 12 + 1, py + h % 7 + 6, 1, 3, RGB(62, 134, 54));
    rect(px + h % 12 + 3, py + h % 7 + 5, 1, 4, RGB(132, 204, 90));
    if (h == 3 && t == GRASS) { disc(px + 8, py + 6, 2, RGB(250, 250, 250)); rect(px + 8, py + 6, 1, 1, RGB(250, 200, 40)); }
    if (h == 11 && t == GRASS) disc(px + 5, py + 10, 1, RGB(240, 120, 170));
    if (t == SOIL || t == WET) {
        rect(px + 1, py + 1, 14, 14, t == WET ? RGB(96, 62, 46) : RGB(168, 116, 70));
        for (int i = 3; i < 14; i += 4) {
            rect(px + 2, py + i, 12, 1, t == WET ? RGB(62, 40, 32) : RGB(122, 80, 50));
            rect(px + 2, py + i + 1, 12, 1, t == WET ? RGB(120, 84, 66) : RGB(196, 144, 92));
        }
    } else if (t == WATER) {
        rect(px, py, TS, TS, RGB(52, 126, 208));
        int w = (tick / 8 + x * 5 + y * 3) % 12;
        rect(px + w, py + 4, 5, 1, RGB(150, 204, 248));
        rect(px + 11 - w, py + 11, 4, 1, RGB(96, 166, 232));
        if (y > 0 && g.map[y - 1][x] != WATER) rect(px, py, TS, 3, RGB(214, 190, 130));
    } else if (t == TREE) {
        int sw = ((tick / 30 + x + y) & 3) == 0;
        rect(px + 3, py + 13, 11, 3, RGB(60, 128, 52));
        rect(px + 6, py + 9, 4, 6, RGB(110, 72, 42));
        disc(px + 7 + sw, py + 6, 6, RGB(30, 100, 50));
        disc(px + 6 + sw, py + 5, 4, RGB(52, 134, 60));
        rect(px + 4 + sw, py + 3, 3, 2, RGB(100, 176, 76));
    }
    if (c) {
        int sw = (tick / 20 + x) & 1;
        rect(px + 7, py + 13 - c * 2, 2, c * 2, RGB(40, 150, 50));
        rect(px + 4 + sw, py + 12 - c, 3, 2, RGB(80, 204, 70));
        rect(px + 9 + sw, py + 11 - c, 3, 2, RGB(80, 204, 70));
        if (c == 4) { disc(px + 8 + sw, py + 4, 4, RGB(228, 80, 36)); rect(px + 6 + sw, py + 2, 2, 2, RGB(255, 180, 110)); }
    }
}

static void building(int px, int shop) {
    int py = 32;
    rect(px - 2, py, 68, 22, shop ? RGB(52, 92, 160) : RGB(172, 60, 50));
    for (int j = 4; j < 22; j += 5) rect(px - 2, py + j, 68, 1, shop ? RGB(36, 66, 120) : RGB(128, 40, 36));
    rect(px, py + 22, 64, 26, RGB(214, 168, 112));
    for (int j = 28; j < 48; j += 6) rect(px, py + j, 64, 1, RGB(176, 130, 82));
    rect(px + 26, py + 30, 12, 18, RGB(96, 58, 36));
    rect(px + 35, py + 39, 2, 2, RGB(250, 210, 80));
    for (int i = 6; i < 60; i += 40) {
        rect(px + i, py + 28, 12, 12, RGB(96, 58, 36));
        rect(px + i + 2, py + 30, 8, 8, RGB(150, 216, 244));
        rect(px + i + 5, py + 30, 2, 8, RGB(96, 58, 36));
    }
    if (shop) {
        for (int i = 0; i < 64; i += 8) rect(px + i, py + 20, 8, 7, (i & 8) ? RGB(245, 245, 235) : RGB(220, 70, 60));
        rect(px + 14, py + 5, 37, 14, RGB(90, 56, 34));
        text(px + 17, py + 7, "SHOP", RGB(255, 225, 120));
    } else {
        rect(px + 48, py - 6, 8, 12, RGB(120, 100, 96));
        for (int i = 0; i < 3; i++) {
            int a = (tick / 2 + i * 10) % 30;
            disc(px + 52 + a / 5, py - 6 - a / 3, 1 + a / 12, RGB(226, 226, 232));
        }
    }
}

static void player(void) {
    int x = g.x, y = g.y, step = moving ? (walk / 6) & 1 : -1, bob = step == 1;
    rect(x + 3, y + 15, 11, 2, RGB(62, 124, 52));
    rect(x + 4, y + 12, 3, step == 0 ? 3 : 4, RGB(70, 52, 90));
    rect(x + 9, y + 12, 3, step == 1 ? 3 : 4, RGB(70, 52, 90));
    y -= bob;
    rect(x + 3, y + 7, 10, 6, RGB(60, 96, 204));
    rect(x + 5, y + 7, 2, 3, RGB(120, 160, 240));
    rect(x + 1, y + 8 + (step == 0), 2, 4, RGB(240, 196, 160));
    rect(x + 13, y + 8 + (step == 1), 2, 4, RGB(240, 196, 160));
    rect(x + 4, y + 1, 8, 7, RGB(244, 200, 164));
    rect(x + 3, y, 10, 3, RGB(232, 188, 72));
    rect(x + 4, y - 3, 8, 3, RGB(232, 188, 72));
    rect(x + 4, y - 1, 8, 1, RGB(180, 60, 50));
    if (diry < 0) rect(x + 4, y + 3, 8, 3, RGB(130, 80, 40));
    else {
        if (dirx <= 0) rect(x + 5, y + 4, 2, 2, RGB(40, 30, 30));
        if (dirx >= 0) rect(x + 9, y + 4, 2, 2, RGB(40, 30, 30));
    }
    if (swing) {
        int tx, ty; target(&tx, &ty);
        int cx = tx * TS + 8, cy = ty * TS + 8 - swing / 2;
        if (held() == HOE) { rect(cx - 1, cy - 6, 2, 10, RGB(130, 84, 48)); rect(cx - 4, cy - 8, 8, 3, RGB(190, 196, 204)); }
        else if (held() == CAN) for (int i = 0; i < 4; i++) rect(cx - 6 + i * 4, cy - 6 + (tick + i * 3) % 10, 2, 3, RGB(140, 204, 255));
        else disc(cx, cy - 4, 2, RGB(255, 230, 90));
    }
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
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) draw_tile(x, y);
    building(2 * TS, 0);
    building(12 * TS, 1);
    int tx, ty; target(&tx, &ty);
    rect(tx * TS, ty * TS, 4, 1, RGB(255, 255, 255)); rect(tx * TS, ty * TS, 1, 4, RGB(255, 255, 255));
    rect(tx * TS + 12, ty * TS + 15, 4, 1, RGB(255, 255, 255)); rect(tx * TS + 15, ty * TS + 12, 1, 4, RGB(255, 255, 255));
    player();
    if (fishing) {
        int bx = tx * TS + 8, by = ty * TS + 8 + ((tick / (fishing == 2 ? 3 : 20)) & 1) * 2;
        int ax = g.x + 8, ay = g.y + 6;
        for (int i = 0; i <= 24; i++) rect(ax + (bx - ax) * i / 24, ay + (by - ay) * i / 24, 1, 1, RGB(240, 240, 240));
        disc(bx, by, 3, RGB(230, 60, 50));
        if (fishing == 2) { rect(g.x + 6, g.y - 18, 4, 8, RGB(255, 220, 40)); rect(g.x + 6, g.y - 8, 4, 3, RGB(255, 220, 40)); }
    }
    rect(0, 0, 480, 16, RGB(40, 28, 24));
    snprintf(s, sizeof s, "DAY %d  GOLD %d  SEEDS %d  EN %d", g.day, g.money, g.seeds, g.energy);
    text(4, 3, s, RGB(255, 230, 150));
    text(456, 3, "V3", RGB(150, 220, 255));
    text(392, 3, names[held()], RGB(255, 255, 255));
    rect(130, 246, 220, 26, RGB(198, 198, 198));
    for (int k = 0; k < 9; k++) slot(132 + k * 24, 247, k, screen_id == PLAY && k == g.tool);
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

int main(void) {
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    sceDisplaySetMode(0, 480, 272);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    new_game();
    load_game();
    say("X USE   L R TOOL   TRIANGLE BAG   START SAVE");
    msgt = 360;
    SceCtrlData pad;
    unsigned int old = 0;
    int buf = 0;
    static const unsigned int btn[10] = { PSP_CTRL_CROSS, PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER, PSP_CTRL_TRIANGLE,
        PSP_CTRL_CIRCLE, PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_START, PSP_CTRL_LEFT, PSP_CTRL_RIGHT };
    for (;;) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int b = pad.Buttons, down = b & ~old;
        old = b;
        int hit = 0, dx = 0, dy = 0;
        for (int i = 0; i < 10; i++) if (down & btn[i]) hit |= 1 << i;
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
    g.x = 19 * TS - 1; g.y = 12 * TS - 8; dirx = 1; diry = 0; g.tool = 4;
    update(K_USE, 0, 0); CHECK(fishing == 1);
    while (fishing == 1) update(0, 0, 0);
    shot("game.ppm");
    update(K_USE, 0, 0); CHECK(g.fish == 1 && !fishing);
    update(K_INV, 0, 0); CHECK(cur == 4);
    update(K_USE, 0, 0); update(K_DOWN, 0, 0); update(K_USE, 0, 0); CHECK(g.inv[4] == NONE && g.inv[13] == ROD);
    shot("bag.ppm");
    update(K_USE, 0, 0); update(K_UP, 0, 0); update(K_USE, 0, 0); CHECK(g.inv[4] == ROD);
    update(K_BACK, 0, 0);
    for (int i = 0; i < 20000; i++) { rnd = rnd * 75 + 74; update(rnd % 7 ? 0 : (rnd >> 8) & 127, (int)(rnd % 3) - 1, (int)(rnd / 3 % 3) - 1); if (i % 100 == 0) draw(); }
    save_game(); int m = g.money; g.money = -1; load_game(); CHECK(g.money == m);
    puts("OK");
    return 0;
}
#endif
