#pragma once
typedef int FRESULT; typedef struct { int x; } FATFS; typedef struct { int x; } FILINFO;
#define FR_OK 0
FRESULT f_mount(FATFS *fs, const char *path, unsigned char now);
FRESULT f_stat(const char *path, FILINFO *fno);
