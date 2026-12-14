/**
 * vmu_names.c: see vmu_names.h.
 */

#include "vmu_names.h"
#include <stdio.h>
#include <string.h>

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

size_t vmu_names_clean(const char *in, size_t n, char *out, size_t cap)
{
    if (cap == 0)
        return 0;
    size_t o = 0;
    const size_t lim = (cap - 1 < VMU_NAMES_PART_MAX) ? cap - 1 : VMU_NAMES_PART_MAX;
    bool space = false;                         /* a space is pending (collapsed, and dropped at the start and end) */

    for (size_t i = 0; i < n && in[i] && o < lim; i++)
    {
        unsigned char c = (unsigned char)in[i];
        const char *rep = NULL;
        char one[2] = { 0, 0 };

        if (c == ' ' || c == '\t')                          { space = true; continue; }
        else if (c == ':')                                  rep = (i + 1 < n && in[i + 1] == ' ') ? " -" : "-";
        else if (c == '/' || c == '\\' || c == '|')         rep = "-";
        else if (c == '"')                                  rep = "'";
        else if (c == '*' || c == '?' || c == '<' || c == '>' || c < 0x20 || c >= 0x7F)
            continue;                                       /* dropped */
        else                                                { one[0] = (char)c; rep = one; }

        if (space && o > 0 && o < lim)
            out[o++] = ' ';
        space = false;
        for (const char *r = rep; *r && o < lim; r++)
        {
            if (*r == ' ' && o > 0 && out[o - 1] == ' ')
                continue;
            out[o++] = *r;
        }
    }
    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '.'))     /* FAT ignores trailing spaces and dots */
        o--;
    out[o] = '\0';
    return o;
}

void vmu_names_game_dir(const char *id, const char *title, char *out, size_t cap)
{
    char cid[VMU_NAMES_PART_MAX + 1], ctitle[VMU_NAMES_PART_MAX + 1];
    vmu_names_clean(id ? id : "", 64, cid, sizeof(cid));
    vmu_names_clean(title ? title : "", 256, ctitle, sizeof(ctitle));

    if (ctitle[0] == '\0' && strcmp(cid, "openmenu") == 0)
        snprintf(ctitle, sizeof(ctitle), "openMenu");       /* openMenu sends its own ID without a title */

    if (cid[0] == '\0')
        snprintf(cid, sizeof(cid), "unknown");
    if (ctitle[0] != '\0' && strcmp(ctitle, cid) != 0)
        snprintf(out, cap, "%s/%s (%s)", VMU_NAMES_ROOT, ctitle, cid);
    else
        snprintf(out, cap, "%s/%s", VMU_NAMES_ROOT, cid);
}

bool vmu_names_matches_id(const char *entry, const char *id)
{
    char cid[VMU_NAMES_PART_MAX + 1];
    size_t idn = vmu_names_clean(id ? id : "", 64, cid, sizeof(cid));
    if (idn == 0 || !entry)
        return false;
    size_t en = strlen(entry);

    if (en == idn)                                          /* "<ID>" */
    {
        for (size_t i = 0; i < idn; i++)
            if (lower((unsigned char)entry[i]) != lower((unsigned char)cid[i]))
                return false;
        return true;
    }
    if (en < idn + 3)                                       /* "... (<ID>)" */
        return false;
    const char *tail = entry + en - (idn + 3);
    if (tail[0] != ' ' || tail[1] != '(' || tail[idn + 2] != ')')
        return false;
    for (size_t i = 0; i < idn; i++)
        if (lower((unsigned char)tail[2 + i]) != lower((unsigned char)cid[i]))
            return false;
    return true;
}

void vmu_names_bank_file(const char *dir, unsigned bank, char *out, size_t cap)
{
    snprintf(out, cap, "%s/bank%u.bin", dir, bank);
}
