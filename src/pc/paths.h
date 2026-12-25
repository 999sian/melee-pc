/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_PATHS_H
#define PC_PATHS_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Caller frees the returned UTF-8 path with SDL_free, like SDL_GetPrefPath.
 * Desktop portable.txt beside the executable selects user/ beside it, and
 * RECOMPLAUNCHER_DATA, when set, selects that folder over both. */
char* pc_get_pref_path(void);
/* The same folder, or cache/ inside RECOMPLAUNCHER_DATA, which that launcher
 * leaves out of save backups. */
char* pc_get_cache_path(void);
/* Everything is kept in one folder: portable.txt or RECOMPLAUNCHER_DATA. */
bool pc_is_portable(void);
#ifdef __cplusplus
}
#endif
#endif
