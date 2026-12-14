/**
 * vmu_names.h
 *
 * Readable names for per-game VMU files on the SD card:
 *
 *   VMU/<title> (<product ID>)/bank0.bin ... bank9.bin      e.g. VMU/Sonic Adventure (T-8101N)/bank0.bin
 *   VMU/<product ID>/bank0.bin ...                          when no title was sent
 *
 * A game's folder is found by its product ID (a folder named exactly the ID, or ending in " (<ID>)"), so a title that changes
 * in openMenu, or a folder renamed by hand, still finds the saves. Pure string handling, no card access.
 */

#ifndef VMU_NAMES_H
#define VMU_NAMES_H

#include <stddef.h>
#include <stdbool.h>

#define VMU_NAMES_ROOT       "VMU"
#define VMU_NAMES_PART_MAX   60      /* longest title or ID kept in a folder name */

/**
 * Make `in` (up to `n` bytes, stops at NUL) safe as part of a FAT file name: characters FAT does not allow are replaced
 * (": " becomes " - ", "/ \ |" become "-", '"' becomes "'", "* ? < >" and control or non-ASCII bytes are dropped), runs of
 * spaces are collapsed, leading and trailing spaces and trailing dots are removed, and the result is cut to
 * VMU_NAMES_PART_MAX characters. Returns the length written (`out` is always NUL-terminated when cap > 0).
 */
size_t vmu_names_clean(const char *in, size_t n, char *out, size_t cap);

/** The folder for a game: "VMU/<title> (<id>)", or "VMU/<id>" with no usable title. `id` and `title` are raw. */
void vmu_names_game_dir(const char *id, const char *title, char *out, size_t cap);

/** True if a folder called `entry` (inside VMU/) belongs to the game with this raw product ID. Not case-sensitive. */
bool vmu_names_matches_id(const char *entry, const char *id);

/** The file for a bank inside a game folder: "<dir>/bank<n>.bin". */
void vmu_names_bank_file(const char *dir, unsigned bank, char *out, size_t cap);

#endif /* VMU_NAMES_H */
