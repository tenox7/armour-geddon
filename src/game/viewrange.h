/* The view range: the U key's detail levels, more of them (viewrange.c). */
#ifndef AG_VIEWRANGE_H
#define AG_VIEWRANGE_H

#define VIEW_LEVELS 13                  /* 0..8 as the original, 9..12 farther */

/* The detail level to start with, and after a change the one chosen; -1: the
 * game's own (2). The front end keeps it in settings.ini. */
extern int view_level;

#endif
