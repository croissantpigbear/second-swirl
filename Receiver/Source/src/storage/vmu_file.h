// vmu_file.h: a bank's file on the SD card, saved so that switching the console off at any moment never loses it.
//
// A save goes: write "<file>.new" completely, rename the present file to "<file>.bak", rename the new one to "<file>". So
// there is a complete copy on the card at every moment:
//
//   power lost while writing        "<file>" is still the previous save
//   power lost between the renames  "<file>.new" is complete, and the next load finishes the job
//   afterwards                      "<file>" is the new save, and "<file>.bak" the one before it
//
// Core 1 only (or before core 1 starts). FatFS only, so it is tested on a PC with the power cut at every single write.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define VMU_FILE_SIZE 131072

typedef enum {
    VMU_FILE_FAILED = -1,       // there is a file but the card would not read it: it must NOT be saved over
    VMU_FILE_MISSING = 0,       // no save yet
    VMU_FILE_OK = 1
} vmu_file_result_t;

// Load a bank (VMU_FILE_SIZE bytes). A file that is too short (cut off by an older firmware's save) is replaced by the backup if
// there is a good one, and is kept as "<file>.bad" either way. A file somebody deleted counts as missing, backup or not.
vmu_file_result_t vmu_file_load(uint8_t *image, const char *path);

// Save a bank. False if anything went wrong; the previous save is then still there.
bool vmu_file_save(const uint8_t *image, const char *path);

// Is there a file for this bank (or a finished save waiting to be renamed to it)? Doesn't read it. FAILED: the card won't say.
vmu_file_result_t vmu_file_exists(const char *path);

// Does this bank hold any game's saves? Reads only its directory, so it is quick. 1 yes, 0 no (or no file), -1 can't be read.
int vmu_file_has_saves(const char *path);
