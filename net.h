/* ---- two players over PSP ad hoc: a shared farm ---- */
typedef struct { unsigned char x, y, map, crop, ctype; } Edit;
typedef struct {
    unsigned int magic;
    unsigned char role, scene, moving, row;
    signed char dx, dy;
    short x, y;
    int day, mins, rain, winter;
    unsigned char rmap[MW], rcrop[MW], rtype[MW], nedit;
    Edit edit[12];
} Packet;
#define NET_MAGIC 0x46524D32u

static Packet mate;            /* the last thing heard from the friend */
static int mate_age = 9999, send_row;
static unsigned char shadow[3][MH][MW], pending[MH][MW];

static void shadow_copy(void) {
    memcpy(shadow[0], g.map, sizeof g.map); memcpy(shadow[1], g.crop, sizeof g.crop); memcpy(shadow[2], g.ctype, sizeof g.ctype);
    memset(pending, 0, sizeof pending);
}

static void net_pack(Packet *p) {
    memset(p, 0, sizeof *p);
    p->magic = NET_MAGIC; p->role = coop; p->scene = g.scene; p->moving = moving; p->dx = dirx; p->dy = diry; p->x = g.x; p->y = g.y;
    p->day = g.day; p->mins = g.mins; p->rain = g.rain; p->winter = g.winter;
    if (coop == 1) { /* the host owns the farm and sends it row by row */
        p->row = send_row = (send_row + 1) % MH;
        memcpy(p->rmap, g.map[p->row], MW); memcpy(p->rcrop, g.crop[p->row], MW); memcpy(p->rtype, g.ctype[p->row], MW);
    } else { /* the guest sends what it changed, several times in case a packet is lost */
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                if (g.map[y][x] != shadow[0][y][x] || g.crop[y][x] != shadow[1][y][x]) {
                    shadow[0][y][x] = g.map[y][x]; shadow[1][y][x] = g.crop[y][x]; shadow[2][y][x] = g.ctype[y][x];
                    pending[y][x] = 25;
                }
                if (pending[y][x] && p->nedit < 12) {
                    Edit e = { x, y, g.map[y][x], g.crop[y][x], g.ctype[y][x] };
                    p->edit[p->nedit++] = e;
                    pending[y][x]--;
                }
            }
    }
}

static void net_apply(const Packet *p) {
    if (p->magic != NET_MAGIC || p->role == coop || p->role < 1 || p->role > 2 || p->scene > LAKE) return;
    if (!mate_age || mate_age > 120) say("FRIEND CONNECTED");
    mate = *p; mate_age = 0;
    if (coop == 1) {
        for (int i = 0; i < p->nedit && i < 12; i++) {
            const Edit *e = &p->edit[i];
            if (e->x < MW && e->y < MH && e->map <= LADDER && e->crop <= 4 && e->ctype < 3) {
                g.map[e->y][e->x] = e->map; g.crop[e->y][e->x] = e->crop; g.ctype[e->y][e->x] = e->ctype;
            }
        }
    } else {
        if (p->day != g.day) { g.day = p->day; g.energy = 100; g.laid = g.milked = g.talked = g.qdone = 0; say("NEW DAY"); }
        g.mins = p->mins; g.rain = p->rain; g.winter = p->winter;
        if (p->row < MH)
            for (int x = 0; x < MW; x++) {
                int y = p->row;
                /* skip tiles the guest has just changed and the host has not heard about yet */
                if (pending[y][x] || g.map[y][x] != shadow[0][y][x] || g.crop[y][x] != shadow[1][y][x]) continue;
                if (p->rmap[x] > LADDER || p->rcrop[x] > 4 || p->rtype[x] > 2) continue;
                shadow[0][y][x] = g.map[y][x] = p->rmap[x]; shadow[1][y][x] = g.crop[y][x] = p->rcrop[x]; shadow[2][y][x] = g.ctype[y][x] = p->rtype[x];
            }
    }
}

#ifndef PC
/* declared here so the build does not depend on how a given SDK release names the structures */
int sceUtilityLoadNetModule(int module);
int sceNetInit(int pool, int cprio, int cstack, int iprio, int istack);
int sceNetAdhocInit(void);
int sceNetAdhocctlInit(int stack, int prio, void *product);
int sceNetAdhocctlConnect(const char *group);
int sceNetAdhocctlDisconnect(void);
int sceNetAdhocctlGetState(int *state);
int sceNetAdhocPdpCreate(unsigned char *mac, unsigned short port, unsigned int bufsize, int flag);
int sceNetAdhocPdpSend(int id, unsigned char *mac, unsigned short port, void *data, unsigned int len, unsigned int timeout, int nonblock);
int sceNetAdhocPdpRecv(int id, unsigned char *mac, unsigned short *port, void *data, int *len, unsigned int timeout, int nonblock);
int sceNetAdhocPdpDelete(int id, int flag);
int sceWlanGetSwitchState(void);
int sceWlanGetEtherAddr(unsigned char *mac);

static int net_ready, pdp = -1;

static int net_start(void) {
    static struct { int type; char id[12]; } product = { 0, "FARM00001" };
    if (!sceWlanGetSwitchState()) { say("TURN ON THE WLAN SWITCH"); return 0; }
    if (!net_ready) {
        sceUtilityLoadNetModule(1); sceUtilityLoadNetModule(2);
        if (sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024) < 0 || sceNetAdhocInit() < 0 || sceNetAdhocctlInit(0x2000, 0x20, &product) < 0) { say("WIRELESS ERROR  RESTART GAME"); return 0; }
        net_ready = 1;
    }
    if (sceNetAdhocctlConnect("FARMCOOP") < 0) { say("CANNOT CONNECT"); return 0; }
    return 1;
}

static void net_stop(void) {
    if (pdp >= 0) sceNetAdhocPdpDelete(pdp, 0);
    pdp = -1;
    if (net_ready) sceNetAdhocctlDisconnect();
}

static void net_tick(void) {
    static unsigned char all[8] = { 255, 255, 255, 255, 255, 255, 255, 255 };
    static Packet out, in;
    if (!coop) return;
    if (pdp < 0) {
        int state = 0;
        unsigned char mac[8] = { 0 };
        if (sceNetAdhocctlGetState(&state) < 0 || state != 1) return;
        sceWlanGetEtherAddr(mac);
        pdp = sceNetAdhocPdpCreate(mac, 309, sizeof(Packet) * 16, 0);
        return;
    }
    if (tick % 3 == 0) { net_pack(&out); sceNetAdhocPdpSend(pdp, all, 309, &out, sizeof out, 0, 1); }
    for (int i = 0; i < 8; i++) {
        unsigned char from[8];
        unsigned short port;
        int len = sizeof in;
        if (sceNetAdhocPdpRecv(pdp, from, &port, &in, &len, 0, 1) < 0) break;
        if (len == sizeof in) net_apply(&in);
    }
}
#else
static int net_start(void) { return 1; }
static void net_stop(void) { }
#endif
