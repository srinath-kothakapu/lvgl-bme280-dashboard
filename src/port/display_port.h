#ifndef DISPLAY_PORT_H
#define DISPLAY_PORT_H

#include <stdbool.h>

#define DISP_HOR_RES 480
#define DISP_VER_RES 320

/* one of display_sdl.c / display_headless.c is linked in */
void display_port_init(void);
bool display_port_closed(void);
void display_port_finish(void);   /* called before a timed run exits */

#endif
