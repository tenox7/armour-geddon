/*
 * The view range (original: 1000:A7A4, 1000:A801, 1000:A835).
 *
 * The 3D view draws the map one cell at a time (a cell is 0x80000 units, about 4 km;
 * the map is 20 x 20 cells). 1000:A7A4 takes the camera's cell ([48DC], [48E4] >> 3)
 * and the cells around it, nearest first, from the table of offsets at DS:B0DE (37
 * of them, out to 3 cells): [B172] cells with all they hold, then [B174] more with
 * only their ground surfaces ([B176] = FFFF, 1000:AA9C), each through 1000:A89D (AX,
 * BX = the cell's x, z; [2304] = FFFF). The objects go into a list sorted by depth
 * (1000:5B84, 200 entries, CS:[574A]), which drops the ones after it is full, and the
 * targets also into the list at DS:1B64 (1000:AB82; no limit there, and the memory
 * from 1B64 is free up to 22CC).
 *
 * The U key (1000:A801; with Shift, down) sets the detail level [B19C]: 0..6, or
 * 0..8 in training mode ([3D46]). 1000:A835 (also at the start, 1000:1EEE, level 2)
 * takes the cell counts from DS:B178[level] and sets every object's draw distance
 * (+28, per axis, 1000:57B8) to its +1E * k / 8, k = DS:B19E[level] (40..120).
 *
 * Here the levels go on to 12, out to 8 cells (about 32 km) and k = 255, and all of
 * them are open outside training mode (a probe at A81B); 0..8 are as the original.
 * Past level 8, A835 (native) sets the original's 37 cells, and a probe at the end of
 * A7A4's loops (A7FA) draws the farther ones, nearest first, until the depth list is
 * full or the target list nears the end of its free memory. The original's loop
 * stays, so up to level 8 everything, the interrupts too, comes as in the original.
 * The level chosen is kept (view_level).
 */
#include <string.h>

#include "native.h"
#include "viewrange.h"

int view_level = -1;

#define LEVEL           0xB19C
#define CELLS_FULL      0xB172
#define CELLS_GROUND    0xB174
#define OFFSETS         0xB0DE          /* 37 x (dx, dz) */
#define LEVEL_CELLS     0xB178          /* 9 x (full, ground only) */
#define LEVEL_K         0xB19E          /* 9 words */
#define OBJECTS         0x5A12          /* object segments, FFFF at the end */
#define DEPTH_NEXT      0x4890          /* next free entry of the depth list */
#define DEPTH_END       0x15E0
#define TARGETS_NEXT    0x1B62
#define TARGETS_SAFE    0x2000          /* the list at 1B64 may go on to 22CC */
#define ORIGINAL_CELLS  37
#define RADIUS2         64              /* the farthest cells: dx^2 + dz^2 <= 64 */

static const struct { int d2, k; } far_levels[VIEW_LEVELS - 9] = {{18, 140}, {32, 170}, {45, 210}, {RADIUS2, 255}};

typedef struct { int8_t dx, dz; } Offset;
static Offset cells[256];
static int ncells;

static int d2(Offset o) { return o.dx * o.dx + o.dz * o.dz; }

/* The original's 37, then the rest out to RADIUS2, nearest first */
static void build_cells(void)
{
    if (ncells) return;
    for (int i = 0; i < ORIGINAL_CELLS; i++) {
        cells[i].dx = (int8_t)rw(SEG_DATA, (uint16_t)(OFFSETS + i * 4));
        cells[i].dz = (int8_t)rw(SEG_DATA, (uint16_t)(OFFSETS + i * 4 + 2));
    }
    ncells = ORIGINAL_CELLS;
    for (int r = 0; r <= RADIUS2; r++)
        for (int dx = -8; dx <= 8; dx++)
            for (int dz = -8; dz <= 8; dz++) {
                Offset o = {(int8_t)dx, (int8_t)dz};
                if (d2(o) != r) continue;
                int seen = 0;
                for (int i = 0; i < ORIGINAL_CELLS && !seen; i++) seen = cells[i].dx == dx && cells[i].dz == dz;
                if (!seen) cells[ncells++] = o;
            }
}

static int cells_within(int r2)
{
    int n = 0;
    while (n < ncells && d2(cells[n]) <= r2) n++;
    return n;
}

/* 1000:A835 for level lv */
static void set_level(int lv)
{
    uint16_t full, ground, k;
    build_cells();
    if (lv <= 8) {
        full = rw(SEG_DATA, (uint16_t)(LEVEL_CELLS + lv * 4));
        ground = rw(SEG_DATA, (uint16_t)(LEVEL_CELLS + lv * 4 + 2));
        k = rw(SEG_DATA, (uint16_t)(LEVEL_K + lv * 2));
    } else {                            /* the original's 37, the rest at A7FA */
        full = ORIGINAL_CELLS;
        ground = 0;
        k = (uint16_t)far_levels[lv - 9].k;
    }
    ww(SEG_DATA, LEVEL, (uint16_t)lv);
    ww(SEG_DATA, CELLS_FULL, full);
    ww(SEG_DATA, CELLS_GROUND, ground);
    uint16_t p = OBJECTS, seg;
    int n = 0;
    cpu.bx = (uint16_t)(lv * 2);
    while ((seg = rw(SEG_DATA, p)) != 0xFFFF) {
        p += 2;
        uint32_t lo = rw(seg, 0x1E), hi = rw(seg, 0x20);
        uint32_t v = (lo * k + ((uint32_t)(uint16_t)(hi * k) << 16)) >> 3;   /* as A85D..A886 */
        ww(SEG_DATA, 0x22D0, (uint16_t)(lo * k));
        ww(SEG_DATA, 0x22D2, (uint16_t)(lo * k >> 16));
        ww(seg, 0x28, (uint16_t)v);
        ww(seg, 0x2A, (uint16_t)(v >> 16));
        cpu.es = seg;
        cpu.bx = 0;
        cpu.dx = (uint16_t)(v >> 16);
        n++;
    }
    cpu.ax = 0xFFFF;
    cpu.cx = k;
    cpu.si = (uint16_t)(p + 2);
    flags_equal();                      /* cmp ax, 0FFFFh */
    charge(13 + (uint64_t)n * 24);      /* with the ret */
}

/* 1000:A835: the detail level BX. At the start (from 1000:1EEE, level 2) the level
 * kept is set instead; from the U key (1000:A82F runs on into A835), it is kept. */
void native_detail_level(void)
{
    int lv = cpu.bx < VIEW_LEVELS ? cpu.bx : VIEW_LEVELS - 1;
    if (rw(cpu.ss, cpu.sp) == 0x1EF1) {
        if (view_level >= 0 && view_level < VIEW_LEVELS) lv = view_level;
    } else {
        view_level = lv;
    }
    set_level(lv);
    ret_near();
}

/* 1000:A81B: the U key compares the level BX with the highest one in CX (6, 8 in
 * training mode): all are open */
void viewrange_probe_cap(void) { cpu.cx = VIEW_LEVELS - 1; }

/* 1000:A7FA: the original's cells are drawn. Past level 8, the farther ones too. */
void viewrange_probe_far_cells(void)
{
    int lv = rw(SEG_DATA, LEVEL);
    if (lv <= 8 || lv >= VIEW_LEVELS) return;
    build_cells();
    int n = cells_within(far_levels[lv - 9].d2);
    uint16_t ax = cpu.ax, bx = cpu.bx, cx = cpu.cx, si = cpu.si;
    for (int i = ORIGINAL_CELLS; i < n; i++) {
        if (rw(SEG_DATA, DEPTH_NEXT) == DEPTH_END || rw(SEG_DATA, TARGETS_NEXT) >= TARGETS_SAFE) break;
        ww(SEG_DATA, 0x2304, 0xFFFF);
        cpu.ax = (uint16_t)(ax + cells[i].dx);
        cpu.bx = (uint16_t)(bx + cells[i].dz);
        push16(0xA7FA);
        cpu.ip = 0xA89D;
        charge(14);
        rt_call(RET_NEAR);
    }
    cpu.ax = ax;
    cpu.bx = bx;
    cpu.cx = cx;
    cpu.si = si;
    cpu.ip = 0xA7FA;
}
