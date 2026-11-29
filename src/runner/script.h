/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lua control of a running game: a script file, and a shell on a socket. */
#ifndef SCRIPT_H
#define SCRIPT_H

/* `file` and `socket_path` may be NULL; with both NULL there is no Lua. */
void script_open(const char *file, const char *socket_path);
/* From the main loop, between slices. 0 once Lua has asked to quit. */
int  script_poll(void);
/* The run is over: the process's exit status as Lua leaves it. */
int  script_close(void);
/* Remove the socket; safe from a signal handler. */
void script_unlink(void);

#endif
