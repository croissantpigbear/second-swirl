/**
 * test_vmu_names.c: readable per-game folder names (src/maple/vmu_names.c).
 */
#include <stdio.h>
#include <string.h>
#include "vmu_names.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_STR(a, b) do { g_checks++; if (strcmp((a), (b)) != 0) { g_fail++; \
    printf("  FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); } } while (0)

static const char *clean(const char *in) { static char o[128]; vmu_names_clean(in, strlen(in), o, sizeof(o)); return o; }
static const char *dir(const char *id, const char *t) { static char o[160]; vmu_names_game_dir(id, t, o, sizeof(o)); return o; }

int main(void)
{
    printf("titles made safe for FAT, readable\n");
    CHECK_STR(clean("Sonic Adventure"), "Sonic Adventure");
    CHECK_STR(clean("Resident Evil Code: Veronica"), "Resident Evil Code - Veronica");
    CHECK_STR(clean("Re:Volt"), "Re-Volt");
    CHECK_STR(clean("AC/DC \\ Test | X"), "AC-DC - Test - X");
    CHECK_STR(clean("Say \"Hi\""), "Say 'Hi'");
    CHECK_STR(clean("Who? *Me* <now>"), "Who Me now");
    CHECK_STR(clean("  lots   of    spaces  "), "lots of spaces");
    CHECK_STR(clean("Ends with dots..."), "Ends with dots");
    CHECK_STR(clean("Caf\xc3\xa9 \x01\x7f!"), "Caf !");                  /* non-ASCII and control bytes dropped */
    CHECK_STR(clean(""), "");
    CHECK_STR(clean("???"), "");
    char longer[200]; memset(longer, 'A', sizeof(longer)); longer[199] = 0;
    CHECK(strlen(clean(longer)) == VMU_NAMES_PART_MAX);
    char tiny[4];
    CHECK(vmu_names_clean("abcdef", 6, tiny, sizeof(tiny)) == 3 && strcmp(tiny, "abc") == 0);
    char nul_mid[] = { 'A', 'B', 0, 'C' };
    CHECK_STR((vmu_names_clean(nul_mid, 4, tiny, sizeof(tiny)), tiny), "AB");

    printf("folder names\n");
    CHECK_STR(dir("T-8101N", "Sonic Adventure"), "VMU/Sonic Adventure (T-8101N)");
    CHECK_STR(dir("MK-51035", "Crazy Taxi"), "VMU/Crazy Taxi (MK-51035)");
    CHECK_STR(dir("T-8101N", ""), "VMU/T-8101N");
    CHECK_STR(dir("T-8101N", NULL), "VMU/T-8101N");
    CHECK_STR(dir("T-8101N", "T-8101N"), "VMU/T-8101N");                /* no "T-8101N (T-8101N)" */
    CHECK_STR(dir("openmenu", ""), "VMU/openMenu (openmenu)");
    CHECK_STR(dir("T-1234", "Code: Veronica"), "VMU/Code - Veronica (T-1234)");
    CHECK_STR(dir("", "x"), "VMU/x (unknown)");
    CHECK(strlen(dir("T-8101N", longer)) < 160);

    printf("a game's folder is found by its product ID, whatever the title\n");
    CHECK(vmu_names_matches_id("Sonic Adventure (T-8101N)", "T-8101N"));
    CHECK(vmu_names_matches_id("My renamed folder (T-8101N)", "T-8101N"));
    CHECK(vmu_names_matches_id("T-8101N", "T-8101N"));
    CHECK(vmu_names_matches_id("sonic adventure (t-8101n)", "T-8101N"));    /* FAT is not case-sensitive */
    CHECK(!vmu_names_matches_id("Sonic Adventure 2 (T-8101N2)", "T-8101N"));
    CHECK(!vmu_names_matches_id("Other (XT-8101N)", "T-8101N"));
    CHECK(!vmu_names_matches_id("Other(T-8101N)", "T-8101N"));              /* needs the space, as the firmware writes it */
    CHECK(!vmu_names_matches_id("T-8101N extra", "T-8101N"));
    CHECK(!vmu_names_matches_id("(T-8101N)", "T-8101N"));
    CHECK(!vmu_names_matches_id("anything", ""));
    CHECK(vmu_names_matches_id("openMenu (openmenu)", "openmenu"));
    /* the folder the firmware makes is always found again */
    const char *ids[] = { "T-8101N", "MK-51035", "openmenu", "HDR-0001", "T-1234" };
    const char *titles[] = { "Sonic Adventure", "", "", "Space: Channel 5", "x" };
    for (int i = 0; i < 5; i++)
    {
        const char *d = dir(ids[i], titles[i]);
        CHECK(vmu_names_matches_id(d + strlen("VMU/"), ids[i]));
    }

    char f[200];
    vmu_names_bank_file("VMU/Sonic Adventure (T-8101N)", 3, f, sizeof(f));
    CHECK_STR(f, "VMU/Sonic Adventure (T-8101N)/bank3.bin");

    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
