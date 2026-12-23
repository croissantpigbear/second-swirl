/*
 * test_stick_fix.c
 *
 * game_stick_fix() (src/maple/vmu_port.h) against the Sonic Adventure dead-zone code as the SA2 input mod reproduces it
 * (shaddatic/sa2b-input-controls, ic_sonicinput.c, CalcDreamcastDeadzone; DZ 12 of 127): what the game makes of the stick
 * should point where the stick points, and say "centred" when it is.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "vmu_port.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* The game: raw bytes in, its own idea of the stick out (-1..1 per axis) */
static void game(uint8_t bx, uint8_t by, double *gx, double *gy)
{
    const double dz = 12.0 / 127.0, adj = 1.0 / (1.0 - dz);
    double x = ((int)bx - 128) / 127.0, y = ((int)by - 128) / 127.0;
    if (x > dz || x < -dz || y > dz || y < -dz)
    {
        x += x < 0.0 ? dz : -dz;
        y += y < 0.0 ? dz : -dz;
        x *= adj;
        y *= adj;
    }
    else
        x = y = 0.0;
    *gx = x; *gy = y;
}

static double angle_err_deg(double ax, double ay, double bx, double by)
{
    double d = atan2(ay, ax) - atan2(by, bx);
    while (d > M_PI) d -= 2 * M_PI;
    while (d < -M_PI) d += 2 * M_PI;
    return fabs(d) * 180.0 / M_PI;
}

int main(void)
{
    printf("Sonic Adventure stick fix\n");

    /* at rest, nothing is added: a part of the game that reads the stick without the bug must see it centred (the plane) */
    uint8_t ax = 128, ay = 128;
    game_stick_fix_xy(&ax, &ay, 12);
    CHECK(ax == 128 && ay == 128);
    ax = 128; ay = 100; game_stick_fix_xy(&ax, &ay, 12);
    CHECK(ax == 140 && ay == game_stick_fix(100, 12));

    /* centred stays centred */
    double gx, gy;
    game(game_stick_fix(128, 12), game_stick_fix(128, 12), &gx, &gy);
    CHECK(gx == 0.0 && gy == 0.0);

    /* the bug as reported: straight forward (x centred) at a light push, without the fix, runs off nearly sideways */
    game(128, 128 - 16, &gx, &gy);
    double bad = angle_err_deg(gx, gy, 0.0, -16.0);
    printf("  without the fix, a light push forward comes out %.0f degrees off\n", bad);
    CHECK(bad > 60.0);

    /* with the fix, every direction at every push past the game's own dead zone comes out where the stick points */
    double worst = 0.0;
    int n = 0;
    for (int deg = 0; deg < 360; deg += 3)
        for (int r = 14; r <= 127; r += 3)
        {
            double a = deg * M_PI / 180.0;
            int dx = (int)lround(r * cos(a)), dy = (int)lround(r * sin(a));
            if (dx > 127) dx = 127;
            if (dy > 127) dy = 127;
            game(game_stick_fix((uint8_t)(128 + dx), 12), game_stick_fix((uint8_t)(128 + dy), 12), &gx, &gy);
            if (gx == 0.0 && gy == 0.0) { CHECK(0); continue; }
            double e = angle_err_deg(gx, gy, dx, dy);
            if (e > worst) worst = e;
            n++;
        }
    printf("  with the fix, worst direction error over %d stick positions: %.2f degrees\n", n, worst);
    CHECK(worst < 4.5);                         /* 1-unit rounding at the lightest pushes; under 1 degree beyond r = 40 */

    /* straight forward is exactly straight, at any push */
    for (int r = 1; r <= 128; r++)
    {
        game(game_stick_fix(128, 12), game_stick_fix((uint8_t)(128 - r), 12), &gx, &gy);
        CHECK(gx == 0.0 && gy < 0.0);
    }
    /* full deflection still reaches the game's full range */
    game(game_stick_fix(255, 12), game_stick_fix(128, 12), &gx, &gy);
    CHECK(gx > 0.99);
    game(game_stick_fix(0, 12), game_stick_fix(128, 12), &gx, &gy);
    CHECK(gx < -0.99);
    /* off: unchanged */
    for (int v = 0; v < 256; v++) CHECK(game_stick_fix((uint8_t)v, 0) == v);

    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
