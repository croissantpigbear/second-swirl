// sd_paths.h: folder and rename helpers for the per-game VMU folders (src/maple/vmu_names.h). FatFS only; every function
// returns false (and does nothing) when no card is mounted.
#pragma once

#include <stdbool.h>
#include <stddef.h>

// Create a folder and any missing parents ("VMU/Sonic Adventure (T-8101N)"). True if it exists afterwards.
bool sd_mkdirs(const char *dir);

// Rename or move a file. Fails if `to` already exists, so nothing is ever overwritten.
bool sd_rename(const char *from, const char *to);

// Find a folder inside `parent` whose name `match` accepts; its name (not the path) goes to `out`. False if none.
bool sd_find_dir(const char *parent, bool (*match)(const char *name, const void *ctx), const void *ctx,
                 char *out, size_t cap);

// Append `len` bytes of text to `path`, creating it; `restart` empties it first. False if no card or the write failed.
bool sd_append_text(const char *path, const char *text, size_t len, bool restart);
