// games.c: see games.h.
#include "games.h"
#include "sd_paths.h"
#include "ff.h"
#include "link/dw_link_proto.h"     // dw_link_split_game_dir(): a folder's name into title and ID
#include "maple/vmu_names.h"
#include "maple/vmu_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECENT_FILE  VMU_NAMES_ROOT "/recent.txt"
#define RECENT_MAX   20             // lines kept
#define LINE_MAX_LEN (9 + GAMES_NAME_MAX)

void games_clean_name(char *name)
{
    for (char *p = name; *p; p++)
        if ((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7E || strchr("\"\\<>&", *p)) *p = ' ';
}

static bool known(const game_entry_t *list, int n, uint32_t hash)
{
    for (int i = 0; i < n; i++)
        if (list[i].hash == hash) return true;
    return false;
}

static void add(game_entry_t *list, int *n, uint32_t hash, const char *name)
{
    if (hash == 0 || known(list, *n, hash)) return;
    game_entry_t *g = &list[(*n)++];
    g->hash = hash;
    if (name && name[0]) snprintf(g->name, sizeof(g->name), "%.*s", GAMES_NAME_MAX - 1, name);
    else                 snprintf(g->name, sizeof(g->name), "Game_%08lX", (unsigned long)hash);
    games_clean_name(g->name);
}

static int read_recent(game_entry_t *list, int max)
{
    FIL f;
    int n = 0;
    if (max > RECENT_MAX) max = RECENT_MAX;
    if (f_open(&f, RECENT_FILE, FA_READ) != FR_OK) return 0;
    static char text[RECENT_MAX * LINE_MAX_LEN + 1];
    UINT got = 0;
    if (f_read(&f, text, sizeof(text) - 1, &got) != FR_OK) got = 0;
    f_close(&f);
    text[got] = '\0';
    for (char *line = strtok(text, "\r\n"); line && n < max; line = strtok(NULL, "\r\n")) {
        char *end;
        uint32_t hash = (uint32_t)strtoul(line, &end, 16);
        if (end != line + 8 || *end != ' ') continue;       // not one of our lines
        add(list, &n, hash, end + 1);
    }
    return n;
}

bool games_note(uint32_t hash, const char *name)
{
    static game_entry_t list[RECENT_MAX + 1];
    int n = 0;
    add(list, &n, hash, name);
    if (n == 0) return false;
    static game_entry_t old[RECENT_MAX];
    int m = read_recent(old, RECENT_MAX);
    if (m > 0 && old[0].hash == list[0].hash && strcmp(old[0].name, list[0].name) == 0) return true;
    for (int i = 0; i < m && n < RECENT_MAX; i++)
        add(list, &n, old[i].hash, old[i].name);

    if (!sd_mkdirs(VMU_NAMES_ROOT)) return false;
    FIL f;
    if (f_open(&f, RECENT_FILE, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;
    bool ok = true;
    for (int i = 0; i < n && ok; i++) {
        char line[LINE_MAX_LEN + 2];
        int len = snprintf(line, sizeof(line), "%08lX %s\n", (unsigned long)list[i].hash, list[i].name);
        UINT put = 0;
        ok = f_write(&f, line, (UINT)len, &put) == FR_OK && put == (UINT)len;
    }
    return f_close(&f) == FR_OK && ok;
}

int games_list(game_entry_t *out, int max)
{
    int n = read_recent(out, max);
    DIR d;
    if (f_opendir(&d, VMU_NAMES_ROOT) != FR_OK) return n;
    static FILINFO fi;
    while (n < max && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (!(fi.fattrib & AM_DIR)) continue;
        char id[VMU_STORE_GAMEID_MAX + 1], title[VMU_NAMES_PART_MAX + 1];
        if (dw_link_split_game_dir(fi.fname, id, sizeof(id), title, sizeof(title)))
            add(out, &n, vmu_store_hash((const uint8_t *)id, strlen(id)), title[0] ? title : id);
    }
    f_closedir(&d);
    return n;
}
