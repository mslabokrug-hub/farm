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
enum { GRASS, SOIL, WET, WATER, HOUSE, BIN, TREE };
enum { HOE, CAN, SEED, HAND, TOOLS };

typedef struct {
    int magic, day, money, seeds, energy, x, y, tool;
    unsigned char map[MH][MW], crop[MH][MW]; /* crop: 0 none, 1..4 growth */
} Game;

static Game g;
static unsigned int *fb;
static int dirx = 0, diry = 1;
static char msg[48];
static int msgt;

static void say(const char *s) { snprintf(msg, sizeof msg, "%s", s); msgt = 120; }

static void rect(int x, int y, int w, int h, unsigned int c) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < 272; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < 480; i++)
            fb[j * 512 + i] = c;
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
    g.magic = 0x4641524D; g.day = 1; g.money = 50; g.seeds = 10; g.energy = 100;
    g.x = 4 * TS; g.y = 5 * TS;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (x == 0 || x == MW - 1 || y == 1 || y == MH - 1) g.map[y][x] = TREE;
    for (int y = 2; y < 5; y++) for (int x = 2; x < 6; x++) g.map[y][x] = HOUSE;
    g.map[4][8] = BIN;
    for (int y = 10; y < 14; y++) for (int x = 21; x < 27; x++) g.map[y][x] = WATER;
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
    if (fread(&t, sizeof t, 1, f) == 1 && t.magic == 0x4641524D) g = t;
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
    if (*t == BIN) {
        if (g.money >= 10) { g.money -= 10; g.seeds += 5; say("BOUGHT 5 SEEDS"); }
        else say("NO MONEY");
        return;
    }
    if (g.tool == HAND) {
        if (*c == 4) { *c = 0; g.money += 15; say("SOLD FOR 15"); }
        return;
    }
    if (g.energy < 2) { say("TOO TIRED  GO SLEEP"); return; }
    if (g.tool == HOE && *t == GRASS) *t = SOIL;
    else if (g.tool == CAN && *t == SOIL) *t = WET;
    else if (g.tool == SEED && (*t == SOIL || *t == WET) && !*c) {
        if (!g.seeds) { say("NO SEEDS"); return; }
        g.seeds--; *c = 1;
    } else return;
    g.energy -= 2;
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

static void draw_tile(int x, int y) {
    int px = x * TS, py = y * TS, t = g.map[y][x], c = g.crop[y][x];
    rect(px, py, TS, TS, RGB(92, 168, 72));
    rect(px + 3, py + 4, 2, 2, RGB(120, 196, 88));
    rect(px + 11, py + 11, 2, 2, RGB(70, 140, 60));
    if (t == SOIL || t == WET) {
        rect(px + 1, py + 1, 14, 14, t == WET ? RGB(92, 60, 44) : RGB(164, 112, 68));
        for (int i = 4; i < 14; i += 5) rect(px + 2, py + i, 12, 1, RGB(70, 46, 32));
    } else if (t == WATER) {
        rect(px, py, TS, TS, RGB(56, 130, 210));
        rect(px + 3, py + 5, 6, 1, RGB(150, 200, 245));
    } else if (t == HOUSE) {
        rect(px, py, TS, TS, y < 3 ? RGB(178, 64, 52) : RGB(208, 160, 104));
        rect(px, py + 15, TS, 1, RGB(110, 60, 40));
        if (y == 4 && x == 4) rect(px + 3, py + 2, 10, 14, RGB(96, 58, 36));
        if (y == 3 && (x == 2 || x == 5)) rect(px + 4, py + 4, 8, 8, RGB(140, 210, 240));
    } else if (t == BIN) {
        rect(px + 1, py + 3, 14, 12, RGB(140, 90, 40));
        rect(px + 1, py + 7, 14, 2, RGB(240, 200, 70));
    } else if (t == TREE) {
        rect(px + 6, py + 10, 4, 6, RGB(100, 66, 40));
        rect(px + 1, py + 2, 14, 9, RGB(36, 108, 52));
        rect(px + 4, py, 8, 4, RGB(36, 108, 52));
    }
    if (c == 1) rect(px + 7, py + 9, 2, 3, RGB(190, 240, 120));
    if (c >= 2) rect(px + 7, py + 12 - c * 2, 2, c * 2, RGB(50, 190, 60));
    if (c >= 3) { rect(px + 4, py + 7, 3, 2, RGB(50, 190, 60)); rect(px + 9, py + 7, 3, 2, RGB(50, 190, 60)); }
    if (c == 4) rect(px + 5, py + 2, 6, 6, RGB(240, 110, 40));
}

static void draw(void) {
    static const char *names[TOOLS] = { "HOE", "WATER", "SEEDS", "HAND" };
    char s[64];
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) draw_tile(x, y);
    int tx, ty; target(&tx, &ty);
    rect(tx * TS, ty * TS, TS, 1, RGB(255, 255, 255));
    rect(tx * TS, ty * TS + 15, TS, 1, RGB(255, 255, 255));
    rect(tx * TS, ty * TS, 1, TS, RGB(255, 255, 255));
    rect(tx * TS + 15, ty * TS, 1, TS, RGB(255, 255, 255));
    int x = g.x, y = g.y;
    rect(x + 4, y, 8, 3, RGB(230, 190, 70));      /* hat */
    rect(x + 4, y + 3, 8, 5, RGB(240, 196, 160)); /* face */
    if (diry >= 0) { if (dirx <= 0) rect(x + 5, y + 4, 2, 2, RGB(30, 30, 30));
                     if (dirx >= 0) rect(x + 9, y + 4, 2, 2, RGB(30, 30, 30)); }
    rect(x + 3, y + 8, 10, 5, RGB(60, 90, 200));
    rect(x + 4, y + 13, 3, 3, RGB(80, 50, 36));
    rect(x + 9, y + 13, 3, 3, RGB(80, 50, 36));

    rect(0, 0, 480, 16, RGB(40, 28, 24));
    snprintf(s, sizeof s, "DAY %d  GOLD %d  SEEDS %d  EN %d", g.day, g.money, g.seeds, g.energy);
    text(4, 3, s, RGB(255, 230, 150));
    text(432, 3, names[g.tool], RGB(255, 255, 255));
    if (msgt > 0) { msgt--; rect(0, 256, 480, 16, RGB(40, 28, 24)); text(4, 259, msg, RGB(255, 255, 255)); }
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
    say("X USE   L R TOOL   START SAVE");
    msgt = 360;
    SceCtrlData pad;
    unsigned int old = 0;
    int buf = 0;
    for (;;) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int b = pad.Buttons, hit = b & ~old;
        old = b;
        int dx = 0, dy = 0;
        if ((b & PSP_CTRL_LEFT) || pad.Lx < 60) dx = -1;
        if ((b & PSP_CTRL_RIGHT) || pad.Lx > 196) dx = 1;
        if ((b & PSP_CTRL_UP) || pad.Ly < 60) dy = -1;
        if ((b & PSP_CTRL_DOWN) || pad.Ly > 196) dy = 1;
        move(dx, dy);
        if (hit & PSP_CTRL_LTRIGGER) g.tool = (g.tool + TOOLS - 1) % TOOLS;
        if (hit & PSP_CTRL_RTRIGGER) g.tool = (g.tool + 1) % TOOLS;
        if (hit & PSP_CTRL_CROSS) action();
        if (hit & PSP_CTRL_START) save_game();
        /* draw into the hidden buffer, then flip */
        buf ^= 1;
        fb = (unsigned int *)(0x44000000 + buf * 0x88000);
        draw();
        sceDisplayWaitVblankStart();
        sceDisplaySetFrameBuf(fb, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    }
    return 0;
}
#else
int main(void) {
    static unsigned int screen[512 * 272];
    fb = screen;
    new_game();
    /* plant, water, sleep, harvest */
    g.x = 10 * TS; g.y = 7 * TS; dirx = 0; diry = 1;
    int x, y; target(&x, &y);
    g.tool = HOE; action(); g.tool = SEED; action();
    for (int i = 0; i < 3; i++) { g.tool = CAN; action(); sleep_day(); }
    if (g.crop[y][x] != 4) return 1;
    for (int i = 0; i < 4; i++) { g.map[9][12 + i] = WET; g.crop[9][12 + i] = i + 1; }
    say("X USE   L R TOOL   START SAVE");
    g.tool = HAND; draw();
    FILE *f = fopen("shot.ppm", "wb");
    fprintf(f, "P6 480 272 255\n");
    for (int j = 0; j < 272; j++) for (int i = 0; i < 480; i++) fwrite(&screen[j * 512 + i], 3, 1, f);
    fclose(f);
    action();
    printf("money=%d seeds=%d\n", g.money, g.seeds);
    save_game(); g.money = 0; load_game();
    printf("loaded money=%d\n", g.money);
    return 0;
}
#endif
