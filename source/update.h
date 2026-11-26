#ifndef UPDATE_H
#define UPDATE_H
/* The update check (libwiiupdate): looks for a newer GitHub release in the background and shows
 * a box offering to install it. Wii build only. */

void update_start(const char *argv0);
/* once per frame after in_update(); nonzero while the box is open and has the controls */
int  update_frame(void);
void update_draw(void);
int  update_exit_requested(void);   /* an update was installed: leave for the loader */

#endif
