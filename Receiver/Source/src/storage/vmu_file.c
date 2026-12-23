// vmu_file.c: see vmu_file.h.
#include "vmu_file.h"
#include "ff.h"
#include "maple/vmu_format.h"

#include <stdio.h>

#define PATH_MAX_LEN 160
#define READ_TRIES   3              // a read error can be a one-off (a loose contact, noise)

static bool with_suffix(char *out, const char *path, const char *suffix)
{
    int n = snprintf(out, PATH_MAX_LEN, "%s%s", path, suffix);
    return n > 0 && n < PATH_MAX_LEN;
}

// FR_OK and the file's size, or why not
static FRESULT size_of(const char *path, FSIZE_t *size)
{
    FILINFO fi;
    FRESULT fr = f_stat(path, &fi);
    *size = fr == FR_OK ? fi.fsize : 0;
    return fr;
}

static bool is_absent(FRESULT fr) { return fr == FR_NO_FILE || fr == FR_NO_PATH; }

static bool is_whole(const char *path)
{
    FSIZE_t size;
    return size_of(path, &size) == FR_OK && size >= VMU_FILE_SIZE;
}

static bool read_once(uint8_t *image, const char *path)
{
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return false;
    UINT n = 0;
    FRESULT fr = f_read(&f, image, VMU_FILE_SIZE, &n);
    f_close(&f);
    return fr == FR_OK && n == VMU_FILE_SIZE;
}

static vmu_file_result_t read_whole(uint8_t *image, const char *path)
{
    for (int i = 0; i < READ_TRIES; i++)
        if (read_once(image, path))
            return VMU_FILE_OK;
    printf("[sd] %s: could not be read\n", path);
    return VMU_FILE_FAILED;
}

vmu_file_result_t vmu_file_load(uint8_t *image, const char *path)
{
    char fresh[PATH_MAX_LEN], backup[PATH_MAX_LEN], bad[PATH_MAX_LEN];
    if (!with_suffix(fresh, path, ".new") || !with_suffix(backup, path, ".bak") || !with_suffix(bad, path, ".bad"))
        return VMU_FILE_FAILED;

    FSIZE_t size;
    FRESULT fr = size_of(path, &size);
    for (int i = 1; i < READ_TRIES && fr != FR_OK && !is_absent(fr); i++)
        fr = size_of(path, &size);

    if (fr == FR_OK && size >= VMU_FILE_SIZE)
        return read_whole(image, path);

    if (is_absent(fr))
    {
        if (!is_whole(fresh))
            return VMU_FILE_MISSING;
        // The power went between the two renames of a save: the new file is complete, so finish the job. (If even that fails,
        // the image can still be read from where it is.)
        printf("[sd] %s: finishing an interrupted save\n", path);
        return read_whole(image, f_rename(fresh, path) == FR_OK ? path : fresh);
    }
    if (fr != FR_OK)
        return VMU_FILE_FAILED;                 // the card isn't answering properly

    // Too short: damaged. Put it aside, and go back to the save before it.
    printf("[sd] %s: only %lu bytes, kept as %s\n", path, (unsigned long)size, bad);
    bool aside = f_rename(path, bad) == FR_OK;
    if (is_whole(fresh))
    {
        if (aside)
            f_rename(fresh, path);
        return read_whole(image, aside ? path : fresh);
    }
    if (is_whole(backup))
        return read_whole(image, backup);       // stays as the backup; the next save writes the file itself
    return VMU_FILE_MISSING;
}

vmu_file_result_t vmu_file_exists(const char *path)
{
    char fresh[PATH_MAX_LEN];
    if (!with_suffix(fresh, path, ".new"))
        return VMU_FILE_FAILED;
    FSIZE_t size;
    FRESULT fr = size_of(path, &size);
    if (fr == FR_OK || (is_absent(fr) && is_whole(fresh)))  // (a whole .new is a save that only lacks its last step)
        return VMU_FILE_OK;
    return is_absent(fr) ? VMU_FILE_MISSING : VMU_FILE_FAILED;
}

int vmu_file_has_saves(const char *path)
{
    char fresh[PATH_MAX_LEN];
    if (!with_suffix(fresh, path, ".new"))
        return -1;
    FIL f;
    FRESULT fr = f_open(&f, path, FA_READ);
    if (is_absent(fr))
    {
        if (!is_whole(fresh))
            return 0;
        fr = f_open(&f, fresh, FA_READ);
    }
    if (fr != FR_OK)
        return -1;
    int used = 0;
    uint8_t block[VMU_FMT_BLOCK_SIZE];
    fr = f_lseek(&f, (FSIZE_t)(VMU_FMT_DIR_BLOCK - VMU_FMT_DIR_BLOCKS + 1) * VMU_FMT_BLOCK_SIZE);
    for (int i = 0; i < VMU_FMT_DIR_BLOCKS && fr == FR_OK && !used; i++)
    {
        UINT n = 0;
        fr = f_read(&f, block, sizeof(block), &n);
        if (fr == FR_OK && n == sizeof(block) && vmu_dir_block_used(block))
            used = 1;
    }
    f_close(&f);
    return fr == FR_OK ? used : -1;
}

static bool write_whole(const uint8_t *image, const char *path)
{
    FIL f;
    FRESULT fr = f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE);
    if (fr == FR_OK)
    {
        UINT n = 0;
        fr = f_write(&f, image, VMU_FILE_SIZE, &n);
        FRESULT fc = f_close(&f);               // the last data and the file's size are written here: it can fail too
        if (fr == FR_OK && fc == FR_OK && n == VMU_FILE_SIZE && is_whole(path))
            return true;
        if (fr == FR_OK)
            fr = fc;
    }
    printf("[sd] writing %s failed (%d)\n", path, (int)fr);
    return false;
}

bool vmu_file_save(const uint8_t *image, const char *path)
{
    char fresh[PATH_MAX_LEN], backup[PATH_MAX_LEN];
    if (!with_suffix(fresh, path, ".new") || !with_suffix(backup, path, ".bak"))
        return false;

    if (!write_whole(image, fresh))
        return false;

    FSIZE_t size;
    FRESULT fr = size_of(path, &size);
    if (fr == FR_OK)
    {
        FRESULT fu = f_unlink(backup);
        if (fu != FR_OK && !is_absent(fu))
            return false;
        fr = f_rename(path, backup);
        if (fr != FR_OK)
        {
            printf("[sd] %s: no backup made (%d)\n", path, (int)fr);
            return false;
        }
    }
    else if (!is_absent(fr))
        return false;

    fr = f_rename(fresh, path);
    if (fr != FR_OK)
        printf("[sd] %s: rename failed (%d)\n", path, (int)fr);
    return fr == FR_OK;
}
