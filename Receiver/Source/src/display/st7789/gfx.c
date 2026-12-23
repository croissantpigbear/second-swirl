/**
 * gfx.c
 *
 * See gfx.h. Shapes are drawn by working out, for each pixel, how far its middle is from the shape's edge: well inside = full
 * colour, well outside = nothing, and within half a pixel of the edge = partly blended, which makes the edges smooth.
 */

#include <math.h>
#include <string.h>
#include "gfx.h"

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

/* Blend RGB565 `s` over `d` with 8-bit alpha (5-bit precision, the usual packed-channel trick). */
static inline gfx_color_t blend565(gfx_color_t d, gfx_color_t s, uint8_t a)
{
    uint32_t a5 = ((uint32_t)a + 4u) >> 3;                  /* 0..32 */
    uint32_t dd = ((uint32_t)d | ((uint32_t)d << 16)) & 0x07E0F81Fu;
    uint32_t ss = ((uint32_t)s | ((uint32_t)s << 16)) & 0x07E0F81Fu;
    uint32_t r  = (ss * a5 + dd * (32u - a5)) >> 5;
    r &= 0x07E0F81Fu;
    return (gfx_color_t)((r | (r >> 16)) & 0xFFFFu);
}

void gfx_begin(gfx_t *g, gfx_color_t *buf, int ox, int oy, int w, int h, gfx_color_t bg)
{
    g->buf = buf; g->ox = ox; g->oy = oy; g->w = w; g->h = h;
    for (int i = 0; i < w * h; i++)
        buf[i] = bg;
}

void gfx_blend_px(gfx_t *g, int x, int y, gfx_color_t c, uint8_t a)
{
    int lx = x - g->ox, ly = y - g->oy;
    if (lx < 0 || ly < 0 || lx >= g->w || ly >= g->h || a == 0)
        return;
    gfx_color_t *p = &g->buf[ly * g->w + lx];
    *p = (a == 255) ? c : blend565(*p, c, a);
}

void gfx_fill_rect(gfx_t *g, int x, int y, int w, int h, gfx_color_t c)
{
    int x0 = imax(x, g->ox), y0 = imax(y, g->oy);
    int x1 = imin(x + w, g->ox + g->w), y1 = imin(y + h, g->oy + g->h);
    for (int yy = y0; yy < y1; yy++)
    {
        gfx_color_t *row = &g->buf[(yy - g->oy) * g->w + (x0 - g->ox)];
        for (int xx = x0; xx < x1; xx++)
            *row++ = c;
    }
}

/* Signed distance from (px,py) to a rounded rectangle centred (cx,cy) with half-sizes hw,hh, radius r. */
/* "Signed": negative inside, 0 on the edge, positive outside */
static float sd_round_rect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - (hw - r);
    float qy = fabsf(py - cy) - (hh - r);
    float ax = qx > 0.f ? qx : 0.f, ay = qy > 0.f ? qy : 0.f;
    float inside = fminf(fmaxf(qx, qy), 0.f);
    return sqrtf(ax * ax + ay * ay) + inside - r;
}

void gfx_round_rect(gfx_t *g, float x, float y, float w, float h, float r,
                    bool has_fill, gfx_color_t fill_c, float border_w, gfx_color_t border_c)
{
    float cx = x + w * 0.5f, cy = y + h * 0.5f, hw = w * 0.5f, hh = h * 0.5f;
    if (r > hh) r = hh;
    if (r > hw) r = hw;
    int x0 = imax((int)floorf(x), g->ox), y0 = imax((int)floorf(y), g->oy);
    int x1 = imin((int)ceilf(x + w), g->ox + g->w), y1 = imin((int)ceilf(y + h), g->oy + g->h);

    for (int yy = y0; yy < y1; yy++)
    {
        for (int xx = x0; xx < x1; xx++)
        {
            float d = sd_round_rect(xx + 0.5f, yy + 0.5f, cx, cy, hw, hh, r);
            float cov_o = clamp01(0.5f - d);        /* how much of the pixel the whole shape covers, 0..1 */
            if (cov_o <= 0.f)
                continue;
            /* and how much the part inside the border covers */
            float cov_i = border_w > 0.f ? clamp01(0.5f - (d + border_w)) : cov_o;

            if (has_fill)
            {
                if (border_w > 0.f)
                    gfx_blend_px(g, xx, yy, border_c, (uint8_t)(cov_o * 255.f + 0.5f));
                gfx_blend_px(g, xx, yy, fill_c, (uint8_t)(cov_i * 255.f + 0.5f));
            }
            else
            {
                gfx_blend_px(g, xx, yy, border_c, (uint8_t)(cov_o * (1.f - cov_i) * 255.f + 0.5f));
            }
        }
    }
}

void gfx_dashed_rect(gfx_t *g, int x, int y, int w, int h, int dash, gfx_color_t c)
{
    int period = dash * 2;
    for (int i = 0; i < w; i++)
        if ((i % period) < dash)
        {
            gfx_blend_px(g, x + i, y, c, 255);
            gfx_blend_px(g, x + i, y + h - 1, c, 255);
        }
    for (int j = 0; j < h; j++)
        if ((j % period) < dash)
        {
            gfx_blend_px(g, x, y + j, c, 255);
            gfx_blend_px(g, x + w - 1, y + j, c, 255);
        }
}

void gfx_line(gfx_t *g, float x0, float y0, float x1, float y1, float width, gfx_color_t c)
{
    float hw = width * 0.5f;
    int bx0 = imax((int)floorf(fminf(x0, x1) - hw - 1.f), g->ox);
    int by0 = imax((int)floorf(fminf(y0, y1) - hw - 1.f), g->oy);
    int bx1 = imin((int)ceilf(fmaxf(x0, x1) + hw + 1.f), g->ox + g->w);
    int by1 = imin((int)ceilf(fmaxf(y0, y1) + hw + 1.f), g->oy + g->h);
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;

    for (int yy = by0; yy < by1; yy++)
    {
        for (int xx = bx0; xx < bx1; xx++)
        {
            float px = xx + 0.5f, py = yy + 0.5f;
            /* the nearest point of the line, as a fraction of its length, then the distance to it */
            float t = len2 > 0.f ? ((px - x0) * dx + (py - y0) * dy) / len2 : 0.f;
            t = clamp01(t);
            float ex = px - (x0 + t * dx), ey = py - (y0 + t * dy);
            float dist = sqrtf(ex * ex + ey * ey);
            float cov = clamp01(hw + 0.5f - dist);
            if (cov > 0.f)
                gfx_blend_px(g, xx, yy, c, (uint8_t)(cov * 255.f + 0.5f));
        }
    }
}

void gfx_polyline(gfx_t *g, const float *pts, int n, float width, gfx_color_t c, bool closed)
{
    for (int i = 0; i + 1 < n; i++)
        gfx_line(g, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], width, c);
    if (closed && n > 2)
        gfx_line(g, pts[2 * (n - 1)], pts[2 * (n - 1) + 1], pts[0], pts[1], width, c);
}

/* ---------------------------------------------------------------- text */

/* A character the font lacks is drawn as "?" */
static const gfx_glyph_t *glyph_for(const gfx_font_t *f, unsigned char ch)
{
    unsigned idx = ch < 128 ? f->cmap[ch] : 0;
    if (idx == 0)
        idx = f->cmap['?'];
    return idx ? &f->glyphs[idx - 1] : NULL;
}

int gfx_text_width(const gfx_font_t *f, const char *s, int spacing)
{
    int w = 0;
    for (; *s; s++)
    {
        const gfx_glyph_t *gl = glyph_for(f, (unsigned char)*s);
        if (gl)
            w += gl->adv + spacing;
    }
    return w;
}

int gfx_text(gfx_t *g, const gfx_font_t *f, int x, int baseline, const char *s, gfx_color_t c, int spacing)
{
    for (; *s; s++)
    {
        const gfx_glyph_t *gl = glyph_for(f, (unsigned char)*s);
        if (!gl)
            continue;
        const uint8_t *a = f->alpha + gl->offset;
        int gx = x + gl->xoff, gy = baseline + gl->yoff;
        for (int j = 0; j < gl->h; j++)
            for (int i = 0; i < gl->w; i++)
            {
                uint8_t av = a[j * gl->w + i];
                if (av)
                    gfx_blend_px(g, gx + i, gy + j, c, av);
            }
        x += gl->adv + spacing;
    }
    return x;
}

int gfx_text_fit(gfx_t *g, const gfx_font_t *f, int x, int baseline, const char *s, gfx_color_t c, int spacing, int max_w)
{
    if (gfx_text_width(f, s, spacing) <= max_w)
        return gfx_text(g, f, x, baseline, s, c, spacing);

    /* Find the longest prefix that fits together with "...". If even the dots do not fit, draw nothing. */
    char buf[64];           /* a longer string is cut to 60 characters first */
    size_t n = strlen(s);
    if (n > sizeof(buf) - 4)
        n = sizeof(buf) - 4;
    int dots_w = gfx_text_width(f, "...", spacing);
    if (max_w < dots_w)
        return x;
    while (n > 0)
    {
        memcpy(buf, s, n);
        buf[n] = '\0';
        if (gfx_text_width(f, buf, spacing) + dots_w <= max_w)
            break;
        n--;
    }
    memcpy(buf + n, "...", 4);
    return gfx_text(g, f, x, baseline, buf, c, spacing);
}

/* ---------------------------------------------------------------- bitmaps */

void gfx_blit_1bpp(gfx_t *g, int x, int y, const uint8_t *bits, int bw, int bh, int scale,
                   gfx_color_t fg, gfx_color_t bg)
{
    int stride = (bw + 7) / 8;
    for (int j = 0; j < bh; j++)
        for (int i = 0; i < bw; i++)
        {
            bool on = (bits[j * stride + (i >> 3)] >> (7 - (i & 7))) & 1;
            gfx_fill_rect(g, x + i * scale, y + j * scale, scale, scale, on ? fg : bg);
        }
}
