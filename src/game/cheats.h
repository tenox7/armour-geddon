/* Cheats of this port (cheats.c). Not in the original game. */
#ifndef AG_CHEATS_H
#define AG_CHEATS_H

extern int cheat_ammo;                  /* weapon counts and fuel never go down, the shield stays
                                           full, and at night the night sight is on */
extern int cheat_god;                   /* god mode: the vehicle driven cannot be damaged or destroyed */
extern int cheat_supplies;              /* everything developed and in stock, the minerals full */

/* Once per frame of every menu and of the cockpit (modeswitch.c, at 0800:11FE). */
void cheats_frame(int in_vehicle);

/* For 0800:53DD (daylight.c): 1 when the night sight is to be taken as on. */
int cheats_night_sight(void);

/* Probe at 1BAA:145F and 149F, the routine that destroys a vehicle (natives.c). */
void cheats_probe_destroy(void);

/* Probes at the crashes: 0800:DDFF, DE07; 1BAA:533B, 5343, 6364, 3C95 (natives.c). */
void cheats_probe_crash(void);

#endif
