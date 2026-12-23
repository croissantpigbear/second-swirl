// sd_paths.c: see sd_paths.h.
#include "sd_paths.h"
#include "ff.h"

#include <string.h>
#include <stdio.h>

// Goes through the path one "/" at a time, making each folder that is missing
bool sd_mkdirs(const char *dir)
{
    char path[256];
    size_t n = strlen(dir);
    if (n == 0 || n >= sizeof(path))
        return false;
    memcpy(path, dir, n + 1);
    for (size_t i = 1; i <= n; i++)
    {
        if (path[i] != '/' && path[i] != '\0')
            continue;
        char saved = path[i];
        path[i] = '\0';
        FRESULT fr = f_mkdir(path);
        if (fr != FR_OK && fr != FR_EXIST)
        {
            printf("[sd] mkdir %s failed: %d\n", path, (int)fr);
            return false;
        }
        path[i] = saved;
    }
    FILINFO fno;
    return f_stat(dir, &fno) == FR_OK && (fno.fattrib & AM_DIR);
}

bool sd_rename(const char *from, const char *to)
{
    FILINFO fno;
    if (f_stat(to, &fno) == FR_OK)
        return false;                       // never replace an existing file
    FRESULT fr = f_rename(from, to);
    if (fr != FR_OK)
        printf("[sd] rename %s -> %s failed: %d\n", from, to, (int)fr);
    return fr == FR_OK;
}

bool sd_find_dir(const char *parent, bool (*match)(const char *name, const void *ctx), const void *ctx,
                 char *out, size_t cap)
{
    DIR d;
    if (f_opendir(&d, parent) != FR_OK)
        return false;
    bool found = false;
    FILINFO fno;
    while (!found && f_readdir(&d, &fno) == FR_OK && fno.fname[0] != '\0')
    {
        if ((fno.fattrib & AM_DIR) && match(fno.fname, ctx) && strlen(fno.fname) < cap)
        {
            memcpy(out, fno.fname, strlen(fno.fname) + 1);
            found = true;
        }
    }
    f_closedir(&d);
    return found;
}

bool sd_append_text(const char *path, const char *text, size_t len, bool restart)
{
    FIL f;
    if (f_open(&f, path, FA_WRITE | (restart ? FA_CREATE_ALWAYS : FA_OPEN_APPEND)) != FR_OK)
        return false;
    UINT bw = 0;
    FRESULT fr = f_write(&f, text, (UINT)len, &bw);
    FRESULT fc = f_close(&f);
    return fr == FR_OK && fc == FR_OK && bw == len;
}
