/*
 * Cheats of this port: unlimited ammunition (with fuel, shield and night sight), god
 * mode and unlimited supplies.
 * (Addresses are run time: 1BAA is Ghidra 23AA, 0800 is Ghidra 1000, DS = 3615.)
 *
 * The vehicle being driven is the record at the near pointer DS:[3D4A]. From the code:
 *   +C0  shield, 0..0CFFh: 0800:B1D6 clamps it to 0CFFh, the cockpit's shield bar shows
 *        its high byte x 2 (1BAA:53EE), and damage is taken from it first (1BAA:2907)
 *   +C2  the damage the shield did not stop (half of it); at 0CFFh the vehicle is
 *        destroyed (1BAA:2915)
 *   +0   the vehicle type (0 heavy tank .. 5 helicopter; FFFFh: none)
 *   +18  0 when the colours may be the night sight's (0800:53DD)
 *   +64, +70, +7C  the three weapon slots, 12 bytes each (0800:4138, 9466): the weapon
 *        type (FFFFh: empty), then at +2 the count, which firing lowers (1BAA:321B, 345E);
 *        at +6 a device's on/off, at +8 its kind (1: the night sight, 0800:9472)
 *   +94  the night sight is on (0800:947B, BAB0): 0800:53DD then uses the hour's
 *        night-sight colours [3E62] (green) in place of [3E60]
 *   +C6  the fuel, 32 bits: filled by type at 1BAA:051B.., used at 0800:B1A1; the
 *        cockpit's bar shows it shifted by +EA (1BAA:45AE)
 * 1BAA:145F destroys the vehicle at SI (a far routine; called by the damage routine at
 * 1BAA:2967, by the self-destruct key at 0800:C373 with [B70A] = FFFFh, and in a link
 * game at 1BAA:D0E0). 1BAA:149F is a second entry, past the message, which the hits
 * on things whose +C2 is a strength take when it falls below 0 (1BAA:0FD0, 2633).
 * Crashes have their own ways, each with its message ([22F4]) and a new state in +0:
 *   0800:DDFF HAS SUNK, 0800:DE07 CRASH LANDED: jumped to from the ground checks of
 *        the vehicle's movement (0800:CDD1.., D666, D814..); they go on at 0800:2D90
 *   1BAA:533B UNDERCARRIAGE COLLAPSED, 1BAA:5343 DESTROYED AFTER HEAVY LANDING: far
 *        routines (0800:E1A3, E1A9)
 *   1BAA:6364 DESTROYED AFTER COLLISION: a near routine of the collision table
 *        (1BAA:6340), which ends in 1BAA:3C95
 *   1BAA:3C95 makes the object at SI explode (+0 = 2Bh): a far routine
 *
 * The items in stock are records of [3BA0] (4Eh) bytes from DS:6CB4: 0..5 the vehicles,
 * 6..11h the weapons and the other equipment, 12h..15h the four minerals, 16h the
 * neutron bomb parts. In a record:
 *   +12  a mineral's most (8000, 8000, 8000, 26000; shown / 8)
 *   +16  the stock (shown up to 999)
 *   +18  development still to do: above 0 the item is NOT DEVELOPED, and the equipment
 *        screen shows NA. instead of the stock (0800:35E2, 377E)
 *   +42  the staff developing it; 0800:E892 takes +42 from +18 each turn and, when +18
 *        reaches 0, gives the staff back to DS:[3D3C] and clears +18 and +42
 *
 * ammo:     in the cockpit, each slot's count is kept at the highest seen for that
 *           vehicle, slot and weapon, so what was loaded stays; the fuel too, at the
 *           highest seen for that vehicle; the shield is kept full; and from 22:00 to
 *           05:59 (DS:8C10 "HH", the dark hours of the table at DS:3D84) 0800:53DD takes
 *           the night sight as on (daylight.c). By day its colours are a pale green.
 * god:      in the cockpit, the shield is kept full and the damage cleared; and
 *           1BAA:145F and 149F return at once for the vehicle driven (not after a
 *           self-destruct, which the player asks for); so do the crashes: the
 *           vehicle stays as it is, on the ground or in the water, and can go on
 * supplies: every frame, each vehicle, weapon and item is developed as 0800:E89D does
 *           it, and stocked: 99 of each vehicle, 999 of everything else; the minerals
 *           are kept at their most. The neutron bomb parts are left alone.
 */
#include "cheats.h"
#include "native.h"

/* DS */
#define VEHICLE         0x3D4A          /* near pointer to the vehicle being driven */
#define HOUR            0x8C10          /* "HH" of the mission clock */
#define SELF_DESTRUCT   0xB70A          /* FFFFh: the player asked for it */
#define ITEMS           0x6CB4
#define ITEM_SIZE       0x3BA0
#define FREE_STAFF      0x3D3C

/* vehicle record */
#define V_TYPE          0x00
#define V_SHIELD        0xC0
#define V_DAMAGE        0xC2
#define V_FUEL          0xC6            /* 32 bits */
#define V_SLOTS         0x64
#define SLOT_SIZE       12
#define SLOTS           3
#define SHIELD_FULL     0x0CFF

/* item record */
#define I_MOST          0x12
#define I_STOCK         0x16
#define I_DEVELOP       0x18
#define I_STAFF         0x42
#define LAST_VEHICLE_ITEM 5
#define LAST_EQUIPMENT  0x11
#define LAST_MINERAL    0x15
#define VEHICLE_STOCK   99
#define ITEM_STOCK      999

int cheat_ammo, cheat_god, cheat_supplies;

/* The highest fuel seen per vehicle, and count per slot for the weapon it held then */
static struct { uint16_t vehicle, vtype, type[SLOTS], count[SLOTS]; uint32_t fuel; } seen[16];
static unsigned nseen;

static unsigned seen_index(uint16_t vehicle, uint16_t vtype)
{
    unsigned i = 0;
    while (i < nseen && seen[i].vehicle != vehicle) i++;
    if (i < nseen && seen[i].vtype == vtype) return i;
    if (i == nseen) i = nseen < 16 ? nseen++ : 15;  /* full: reuse the last entry */
    seen[i].vehicle = vehicle;                      /* new, or another type in the record */
    seen[i].vtype = vtype;
    seen[i].fuel = 0;
    for (unsigned s = 0; s < SLOTS; s++) seen[i].type[s] = 0xFFFF, seen[i].count[s] = 0;
    return i;
}

static void unlimited_ammo(uint16_t v)
{
    unsigned k = seen_index(v, rw(SEG_DATA, (uint16_t)(v + V_TYPE)));
    uint32_t fuel = rw(SEG_DATA, (uint16_t)(v + V_FUEL)) | (uint32_t)rw(SEG_DATA, (uint16_t)(v + V_FUEL + 2)) << 16;
    if ((int32_t)fuel > (int32_t)seen[k].fuel) seen[k].fuel = fuel;
    else if (fuel != seen[k].fuel) {
        ww(SEG_DATA, (uint16_t)(v + V_FUEL), (uint16_t)seen[k].fuel);
        ww(SEG_DATA, (uint16_t)(v + V_FUEL + 2), (uint16_t)(seen[k].fuel >> 16));
    }
    for (unsigned s = 0; s < SLOTS; s++) {
        uint16_t slot = (uint16_t)(v + V_SLOTS + s * SLOT_SIZE);
        uint16_t type = rw(SEG_DATA, slot), count = rw(SEG_DATA, (uint16_t)(slot + 2));
        if (type & 0x8000) continue;                    /* empty */
        if (type != seen[k].type[s]) {                  /* another weapon in the slot */
            seen[k].type[s] = type;
            seen[k].count[s] = count;
        }
        if ((int16_t)count > (int16_t)seen[k].count[s]) seen[k].count[s] = count;
        else if (count != seen[k].count[s]) ww(SEG_DATA, (uint16_t)(slot + 2), seen[k].count[s]);
    }
}

static void unlimited_supplies(void)
{
    uint16_t size = rw(SEG_DATA, ITEM_SIZE);
    if (size != 0x4E) return;                           /* not the game's item table */
    for (unsigned i = 0; i <= LAST_MINERAL; i++) {
        uint16_t r = (uint16_t)(ITEMS + i * size);
        if (i > LAST_EQUIPMENT) {                       /* a mineral */
            uint16_t most = rw(SEG_DATA, (uint16_t)(r + I_MOST));
            if (rw(SEG_DATA, (uint16_t)(r + I_STOCK)) < most) ww(SEG_DATA, (uint16_t)(r + I_STOCK), most);
            continue;
        }
        if ((int16_t)rw(SEG_DATA, (uint16_t)(r + I_DEVELOP)) > 0) {    /* developed now, as 0800:E89D */
            ww(SEG_DATA, FREE_STAFF, (uint16_t)(rw(SEG_DATA, FREE_STAFF) + rw(SEG_DATA, (uint16_t)(r + I_STAFF))));
            ww(SEG_DATA, (uint16_t)(r + I_DEVELOP), 0);
            ww(SEG_DATA, (uint16_t)(r + I_STAFF), 0);
        }
        uint16_t stock = i <= LAST_VEHICLE_ITEM ? VEHICLE_STOCK : ITEM_STOCK;
        if ((int16_t)rw(SEG_DATA, (uint16_t)(r + I_STOCK)) < (int16_t)stock) ww(SEG_DATA, (uint16_t)(r + I_STOCK), stock);
    }
}

void cheats_frame(int in_vehicle)
{
    if (cheat_supplies) unlimited_supplies();
    if (!in_vehicle) return;
    uint16_t v = rw(SEG_DATA, VEHICLE);
    if (!v) return;
    if (cheat_god || cheat_ammo) ww(SEG_DATA, (uint16_t)(v + V_SHIELD), SHIELD_FULL);
    if (cheat_god) ww(SEG_DATA, (uint16_t)(v + V_DAMAGE), 0);
    if (cheat_ammo) unlimited_ammo(v);
}

int cheats_night_sight(void)
{
    if (!cheat_ammo) return 0;
    int hour = (rb(SEG_DATA, HOUR) - '0') * 10 + (rb(SEG_DATA, HOUR + 1) - '0');
    return hour >= 22 || hour < 6;
}

/* The vehicle driven survives: return from 1BAA:145F before it does anything */
void cheats_probe_destroy(void)
{
    if (cpu.ds != SEG_DATA || cpu.si != rw(SEG_DATA, VEHICLE)) return;
    int saved = cheat_god && !rw(SEG_DATA, SELF_DESTRUCT);
    fprintf(stderr, "[cheat] vehicle %04X %s\n", cpu.si, saved ? "not destroyed (god mode)" : "destroyed");
    if (!saved) return;
    ret_far();
    charge(4);
}

/* The crashes of the vehicle driven do not happen in god mode */
void cheats_probe_crash(void)
{
    if (!cheat_god || cpu.ds != SEG_DATA || !cpu.si || cpu.si != rw(SEG_DATA, VEHICLE)) return;
    if (cpu.cs == SEG_MAIN) cpu.ip = 0x2D90;            /* DDFF, DE07: on as after the crash */
    else if (cpu.ip == 0x6364) ret_near();
    else ret_far();                                     /* 533B, 5343, 3C95 */
    charge(4);
}
