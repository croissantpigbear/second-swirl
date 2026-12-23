// games.h: which games have been played, for the settings page's list. Kept on the SD card, as "<code> <name>" lines in
// VMU/recent.txt, the latest first. FatFS only.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define GAMES_NAME_MAX  28          // with the final NUL; as game_cfg_t's name
#define GAMES_MAX       40

typedef struct {
    uint32_t hash;                  // the code its settings are kept under
    char     name[GAMES_NAME_MAX];  // safe to put in JSON and HTML as it is
} game_entry_t;

// Put a game at the top of recent.txt (nothing is written if it is there already). False if the card didn't take it.
bool games_note(uint32_t hash, const char *name);

// The games in recent.txt, then any others that have a save folder in VMU/. Returns how many (at most `max`).
int games_list(game_entry_t *out, int max);

// Replace what means something in JSON or HTML by spaces.
void games_clean_name(char *name);
