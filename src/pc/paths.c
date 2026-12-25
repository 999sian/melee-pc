/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "paths.h"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

/* RecompLauncher (https://recomplauncher.com) names the one folder a game may
 * write to, and creates it before the game starts. */
static const char* launcher_data_dir(void) {
    const char* dir = SDL_getenv("RECOMPLAUNCHER_DATA");
    return dir && dir[0] ? dir : NULL;
}

bool pc_is_portable(void) {
    if (launcher_data_dir())
        return true;
#if defined(__ANDROID__) || defined(__APPLE__) && TARGET_OS_IPHONE
    return false;
#else
    const char* base = SDL_GetBasePath();
    if (!base)
        return false;
    char* marker = NULL;
    SDL_asprintf(&marker, "%sportable.txt", base);
    SDL_PathInfo info;
    bool portable = marker && SDL_GetPathInfo(marker, &info) && info.type == SDL_PATHTYPE_FILE;
    SDL_free(marker);
    return portable;
#endif
}

static char* make_directory(char* path) {
    if (path && !SDL_CreateDirectory(path)) {
        SDL_free(path);
        return NULL;
    }
    return path;
}

char* pc_get_pref_path(void) {
    if (!pc_is_portable())
        return SDL_GetPrefPath(NULL, "melee-pc");
    char* path = NULL;
    if (launcher_data_dir())
        SDL_asprintf(&path, "%s/", launcher_data_dir());
    else
        SDL_asprintf(&path, "%suser/", SDL_GetBasePath());
    return make_directory(path);
}

char* pc_get_cache_path(void) {
    if (!launcher_data_dir())
        return pc_get_pref_path();
    char* path = NULL;
    SDL_asprintf(&path, "%s/cache/", launcher_data_dir());
    return make_directory(path);
}
