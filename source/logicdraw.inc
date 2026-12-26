// The logic display: a picture kept from one flush to the next, painted by the draw instructions.
// Included by logic.inc. GPL-3.0.
#include "logic_font.h"

static int16_t clamp16(double v) { return v > 16000 ? 16000 : v < -16000 ? -16000 : (int16_t)v; }

// draw print turns the text buffer into one command a letter, placed as the alignment asks.
static void drawText(Proc *p, int x, int y, int align) {
    if (!p->textLen) return;
    int widest = 0, lines = 1, width = 0;
    for (int i = 0; i < p->textLen; i++) {
        if (p->text[i] == '\n') { if (width > widest) widest = width; width = 0; lines++; }
        else if ((p->text[i] & 0xc0) != 0x80) width++;
    }
    if (width > widest) widest = width;
    float ha = ((align & 8 ? -1 : 0) + 1 + (align & 16 ? 1 : 0)) / 2.0f;      // left, right
    float va = ((align & 4 ? -1 : 0) + 1 + (align & 2 ? 1 : 0)) / 2.0f;       // bottom, top
    int dx = -(int)(widest * FONT_ADVANCE * ha), dy = -(int)(lines * FONT_LINE * va) + (lines - 1) * FONT_LINE;
    int cx = x, cy = y;
    for (int i = 0; i < p->textLen && p->drawCount < LOGIC_DRAWS; i++) {
        unsigned char c = p->text[i];
        if (c == '\n') { cy -= FONT_LINE; cx = x; continue; }
        if ((c & 0xc0) == 0x80) continue;
        if (c > 32) p->draws[p->drawCount++] = (DrawCmd){D_PRINT, clamp16(cx + dx), clamp16(cy + dy), c < 127 ? c : '?', 0, 0, 0, 0};
        cx += FONT_ADVANCE;
    }
    p->textLen = 0;
    p->text[0] = 0;
}

static void paint(Screen *s, int x, int y) {                 // one pixel, y counted from the bottom
    if (x < 0 || y < 0 || x >= s->side || y >= s->side) return;
    uint16_t *at = &s->pixel[(s->side - 1 - y) * s->side + x];
    int a = s->color & 255, r = s->color >> 24, g = s->color >> 16 & 255, b = s->color >> 8 & 255;
    if (a < 255) {
        int or_ = (*at >> 11) << 3, og = (*at >> 5 & 63) << 2, ob = (*at & 31) << 3;
        r = or_ + (r - or_) * a / 255;
        g = og + (g - og) * a / 255;
        b = ob + (b - ob) * a / 255;
    }
    *at = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}

static void place(const Screen *s, float x, float y, float *ox, float *oy) {
    *ox = s->mat[0] * x + s->mat[1] * y + s->mat[2];
    *oy = s->mat[3] * x + s->mat[4] * y + s->mat[5];
}

// A triangle already transformed: every pixel whose centre is inside.
static void fill(Screen *s, const float *x, const float *y) {
    float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    if (fabsf(area) < 1e-6f) return;
    float lx = fminf(x[0], fminf(x[1], x[2])), hx = fmaxf(x[0], fmaxf(x[1], x[2]));
    float ly = fminf(y[0], fminf(y[1], y[2])), hy = fmaxf(y[0], fmaxf(y[1], y[2]));
    int x0 = lx < 0 ? 0 : (int)lx, x1 = hx >= s->side ? s->side - 1 : (int)hx;
    int y0 = ly < 0 ? 0 : (int)ly, y1 = hy >= s->side ? s->side - 1 : (int)hy;
    for (int py = y0; py <= y1; py++)
        for (int px = x0; px <= x1; px++) {
            float cx = px + 0.5f, cy = py + 0.5f;
            bool in = true;
            for (int k = 0; in && k < 3; k++) {
                int n = (k + 1) % 3;
                float side = (x[n] - x[k]) * (cy - y[k]) - (y[n] - y[k]) * (cx - x[k]);
                // a pixel on an edge two triangles share goes to one of them only
                bool edge = y[n] - y[k] > 0 || (y[n] == y[k] && x[n] - x[k] < 0);
                if (area < 0) { side = -side; edge = !edge; }
                in = side > 0 || (side == 0 && edge);
            }
            if (in) paint(s, px, py);
        }
}

static void triangle(Screen *s, float ax, float ay, float bx, float by, float cx, float cy) {
    float x[3], y[3];
    place(s, ax, ay, &x[0], &y[0]);
    place(s, bx, by, &x[1], &y[1]);
    place(s, cx, cy, &x[2], &y[2]);
    fill(s, x, y);
}
static void quad(Screen *s, float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
    triangle(s, ax, ay, bx, by, cx, cy);
    triangle(s, ax, ay, cx, cy, dx, dy);
}
static void rect(Screen *s, float x, float y, float w, float h) { quad(s, x, y, x + w, y, x + w, y + h, x, y + h); }
static void line(Screen *s, float x0, float y0, float x1, float y1) {
    float len = hypotf(x1 - x0, y1 - y0), half = s->stroke / 2;
    if (len < 1e-4f || half <= 0) return;
    float nx = -(y1 - y0) / len * half, ny = (x1 - x0) / len * half;
    quad(s, x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 - nx, y1 - ny, x1 + nx, y1 + ny);
}

static void screenDraw(Screen *s, const DrawCmd *cmds, int count) {
    for (int i = 0; i < count; i++) {
        const DrawCmd *d = &cmds[i];
        float x = d->x, y = d->y;
        s->ops++;
        switch (d->type) {
        case D_CLEAR: {
            uint16_t c = (d->x & 255) >> 3 << 11 | (d->y & 255) >> 2 << 5 | (d->p1 & 255) >> 3;
            for (int k = 0; k < s->side * s->side; k++) s->pixel[k] = c;
            break;
        }
        case D_COLOR: s->color = rgba(d->x & 255, d->y & 255, d->p1 & 255, d->p2 & 255); break;
        case D_COL: s->color = d->color; break;
        case D_STROKE: s->stroke = x; break;
        case D_LINE: line(s, x, y, d->p1, d->p2); break;
        case D_RECT: rect(s, x, y, d->p1, d->p2); break;
        case D_LINERECT:
            line(s, x, y, x + d->p1, y); line(s, x + d->p1, y, x + d->p1, y + d->p2);
            line(s, x + d->p1, y + d->p2, x, y + d->p2); line(s, x, y + d->p2, x, y);
            break;
        case D_POLY: case D_LINEPOLY: {
            int sides = d->p1 < 3 ? 3 : d->p1 > 25 ? 25 : d->p1;
            for (int k = 0; k < sides; k++) {
                float a = (d->p3 + 360.0f * k / sides) * 0.017453292f, b = (d->p3 + 360.0f * (k + 1) / sides) * 0.017453292f;
                float ax = x + cosf(a) * d->p2, ay = y + sinf(a) * d->p2, bx = x + cosf(b) * d->p2, by = y + sinf(b) * d->p2;
                if (d->type == D_POLY) triangle(s, x, y, ax, ay, bx, by);
                else line(s, ax, ay, bx, by);
            }
            break;
        }
        case D_TRIANGLE: triangle(s, x, y, d->p1, d->p2, d->p3, d->p4); break;
        case D_IMAGE: {                                        // the icon of what is named, turned about its middle
            int type = d->color >> 16, id = d->color & 0xffff;
            const uint16_t *art = gameIcon(type, id);
            float size = d->p2, a = d->p3 * 0.017453292f, c = cosf(a), n = sinf(a);
            uint32_t kept = s->color;
            for (int py = 0; art && py < ICON_SIDE; py++)
                for (int px = 0; px < ICON_SIDE; px++) {
                    uint16_t v = art[py * ICON_SIDE + px];
                    if (!(v & 15)) continue;                  // RGBA4: clear
                    float u0 = ((float)px / ICON_SIDE - 0.5f) * size, v0 = (0.5f - (float)(py + 1) / ICON_SIDE) * size, step = size / ICON_SIDE;
                    s->color = rgba((v >> 12) * 17, (v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17 * (kept & 255) / 255);
                    float qx[4] = {u0, u0 + step, u0 + step, u0}, qy[4] = {v0, v0, v0 + step, v0 + step};
                    for (int k = 0; k < 4; k++) { float rx = qx[k] * c - qy[k] * n; qy[k] = qx[k] * n + qy[k] * c + y; qx[k] = rx + x; }
                    quad(s, qx[0], qy[0], qx[1], qy[1], qx[2], qy[2], qx[3], qy[3]);
                }
            s->color = kept;
            break;
        }
        case D_PRINT: {
            const uint8_t *glyph = FONT[d->p1 - 32];
            for (int row = 0; row < FONT_HEIGHT; row++)
                for (int col = 0; col < FONT_WIDTH; col++)
                    if (glyph[row] >> col & 1) rect(s, x + col, y + FONT_HEIGHT - 1 - row, 1, 1);
            break;
        }
        case D_TRANSLATE:
            s->mat[2] += s->mat[0] * x + s->mat[1] * y;
            s->mat[5] += s->mat[3] * x + s->mat[4] * y;
            break;
        case D_SCALE: {
            float sx = x * 0.05f, sy = y * 0.05f;
            s->mat[0] *= sx; s->mat[3] *= sx; s->mat[1] *= sy; s->mat[4] *= sy;
            break;
        }
        case D_ROTATE: {
            float a = d->p1 * 0.017453292f, c = cosf(a), n = sinf(a), m0 = s->mat[0], m1 = s->mat[1], m3 = s->mat[3], m4 = s->mat[4];
            s->mat[0] = m0 * c + m1 * n; s->mat[1] = m1 * c - m0 * n;
            s->mat[3] = m3 * c + m4 * n; s->mat[4] = m4 * c - m3 * n;
            break;
        }
        case D_RESET: screenReset(s); break;
        }
    }
    s->version++;
}
