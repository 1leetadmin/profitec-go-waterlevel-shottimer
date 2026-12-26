// Draws the looks from look files: a still background picture plus a list of shapes for every tenth of a
// second of a recorded 30 s shot. Only the places where the list changes are redrawn. Times and words are
// live text: the file says where and in which font, the timer fills in the value. Everything is read in
// place from `DATA`, so the data must be in memory-mapped flash. No Arduino in here: it is also
// compiled on a computer to check looks.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include "miniz.h"

namespace LookDraw {

static const int SW = 320, SH = 240, RUNF = 361, DONEF = 361, NFRAMES = 1 + RUNF + DONEF,   // order: ready, then run 0, done 0, run 1, done 1, ...
            MAXL = 256, MAXD = 40, CHUNK_MAX = 8 * 1024, LIVE_MAX = 40;

static inline uint16_t r16(const uint8_t* p) { return p[0] | p[1] << 8; }
static inline int16_t s16(const uint8_t* p) { return (int16_t)r16(p); }
static inline uint32_t r32(const uint8_t* p) { return r16(p) | (uint32_t)r16(p + 2) << 16; }
static inline float q3(const uint8_t* p) { return s16(p) / 8.0f; }

static const uint8_t* DATA;                       // the data partition
static uint8_t *bgBuf, *chunkBuf[2];
static tinfl_decompressor* inf;
static bool unpack(const uint8_t* src, size_t n, uint8_t* dst, size_t out) {
    tinfl_init(inf);
    return TINFL_STATUS_DONE == tinfl_decompress(inf, src, &n, dst, dst, &out, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
}

// ---------- what the timer fills in ----------
struct Live {
    int tenths = 0;                 // the big number, in tenths of a second
    int diff = 0;                   // tenths from the target
    int last = -1;                  // last shot in tenths, -1 = none yet
    int target = 0;                 // seconds, 0 = none
    const char* status = "";
};
// ---------- one look ----------
static const uint8_t* LK;        // look header
static uint16_t pal[256];
static int curBg = -1;
static int chunkAt[2] = {-1, -1};
static int lookCount() { return r16(DATA + 4); }
static const uint8_t* lookAt(int i) { return DATA + r32(DATA + 16 + 4 * i); }
static const uint8_t* fontAt(int i) { return DATA + r32(DATA + 16 + 4 * (lookCount() + i)); }
static const uint8_t* bitmapAt(int i) { return DATA + r32(DATA + 16 + 4 * (lookCount() + r16(DATA + 6) + i)); }
static const uint8_t* imageAt(int i) { return DATA + r32(DATA + 16 + 4 * (lookCount() + r16(DATA + 6) + r16(DATA + 8) + i)); }
// header: u16 number, char name[32], u8 zoneBg[3], u8 nbg, u16 nchunks, {u32 off, u32 len} x 3, u32 pool table,
// then {u32 off, u32 len, u32 raw, u32 first frame} x nchunks
static const char* lookName() { return (const char*)LK + 2; }
static void useBg(int k) {
    if(k == curBg) return;
    curBg = k;
    const uint8_t* e = LK + 40 + 8 * k;
    const uint8_t* p = DATA + r32(e);
    memcpy(pal, p + 4, 512);
    if(r32(p) == 0) unpack(p + 516, r32(e + 4) - 516, bgBuf, SW * SH);
    else {                              // first background, then this one's runs: u32 count, {u32 at, u16 len, bytes}
        const uint8_t* b = DATA + r32(LK + 40);
        unpack(b + 516, r32(LK + 44) - 516, bgBuf, SW * SH);
        const uint8_t* q = p + 516;
        uint32_t runs = r32(q); q += 4;
        for(uint32_t i = 0; i < runs; i++) { uint32_t at = r32(q); int n = r16(q + 4); memcpy(bgBuf + at, q + 6, n); q += 6 + n; }
    }
}
static void useLook(int i) { LK = lookAt(i); curBg = -1; chunkAt[0] = chunkAt[1] = -1; }

// The shapes of one frame. Two chunk buffers are kept so the last frame stays readable for comparison.
struct Frame { const uint8_t* s[MAXL]; int n; int slot; Live live; };
static bool readFrame(int f, int keepSlot, Frame& out) {
    int nch = r16(LK + 38), c = 0;
    while(c + 1 < nch && (int)r32(LK + 68 + 16 * (c + 1) + 12) <= f) c++;
    int slot = chunkAt[0] == c ? 0 : chunkAt[1] == c ? 1 : -1;
    if(slot < 0) {
        slot = keepSlot == 0 ? 1 : 0;
        const uint8_t* e = LK + 68 + 16 * c;
        chunkAt[slot] = -1;
        if(!unpack(DATA + r32(e), r32(e + 4), chunkBuf[slot], r32(e + 8))) return false;
        chunkAt[slot] = c;
    }
    const uint8_t* b = chunkBuf[slot];
    int nf = r16(b), first = r32(LK + 68 + 16 * c + 12);
    const uint8_t* pool = DATA + r32(LK + 64);
    const uint8_t* frameOff = b + 4;
    const uint8_t* shapeOff = frameOff + 4 * nf;
    const uint8_t* list = b + r32(frameOff + 4 * (f - first));
    out.n = r16(list) < MAXL ? r16(list) : MAXL;
    for(int i = 0; i < out.n; i++) {
        uint16_t id = r16(list + 2 + 2 * i);
        out.s[i] = id & 0x8000 ? DATA + r32(pool + 4 * (id & 0x7fff)) : b + r32(shapeOff + 4 * id);
    }
    out.slot = slot;
    return true;
}

// record: u16 length, u8 type, u8 flags, i16 x0 y0 x1 y1, paint, [clip polygons], body
enum { S_POLY, S_ARC, S_TEXT, S_NEEDLE, S_SHINE, S_BITMAP, S_DOT, S_LINE, S_LIVE };
struct Box { int x0, y0, x1, y1; };
static Box boxOf(const uint8_t* s) { return {s16(s + 4), s16(s + 6), s16(s + 8), s16(s + 10)}; }

// ---------- painting ----------
struct Paint { int kind, alpha; uint16_t col; float x0, y0, x1, y1; int n; const uint8_t* stops; };
static inline void mix(uint16_t& d, uint16_t s, int a) {   // a 0..32
    uint32_t dd = (d | (uint32_t)d << 16) & 0x07E0F81F, ss = (s | (uint32_t)s << 16) & 0x07E0F81F;
    uint32_t r = (dd + (((ss - dd) * a) >> 5)) & 0x07E0F81F;
    d = r | r >> 16;
}
static inline uint16_t times(uint16_t d, uint16_t s) {
    return ((d >> 11) * (s >> 11) / 31) << 11 | (((d >> 5) & 63) * ((s >> 5) & 63) / 63) << 5 | ((d & 31) * (s & 31) / 31);
}
static const uint8_t* readPaint(const uint8_t* p, Paint& t) {
    t.kind = p[0]; t.alpha = p[1]; t.col = r16(p + 2); p += 4;
    if(t.kind) {
        t.x0 = q3(p); t.y0 = q3(p + 2); t.x1 = q3(p + 4); t.y1 = q3(p + 6);
        t.n = p[8]; t.stops = p + 9; p += 9 + 4 * t.n;
    }
    return p;
}
// colour and strength of a paint at one pixel
static inline void sample(const Paint& t, int x, int y, uint16_t& col, int& a) {
    if(!t.kind) { col = t.col; a = t.alpha; return; }
    float u;
    if(t.kind == 1) {
        float dx = t.x1 - t.x0, dy = t.y1 - t.y0, l = dx * dx + dy * dy;
        u = l > 0 ? ((x + .5f - t.x0) * dx + (y + .5f - t.y0) * dy) / l : 0;
    } else u = (hypotf(x + .5f - t.x0, y + .5f - t.y0) - t.x1) / fmaxf(.001f, t.y1 - t.x1);
    const uint8_t* s = t.stops;
    int i = 0, v = u <= 0 ? 0 : u >= 1 ? 255 : (int)(u * 255);
    while(i < t.n - 1 && v > s[4 * (i + 1)]) i++;
    const uint8_t* a0 = s + 4 * i;
    if(v <= a0[0] || i == t.n - 1) { col = r16(a0 + 2); a = a0[1]; }
    else {
        const uint8_t* a1 = a0 + 4;
        int k = (v - a0[0]) * 32 / (a1[0] - a0[0] > 0 ? a1[0] - a0[0] : 1);
        col = r16(a0 + 2); mix(col, r16(a1 + 2), k);
        a = a0[1] + ((a1[1] - a0[1]) * k >> 5);
    }
    a = a * t.alpha >> 5;
}

// How much of each pixel of one row lies inside a set of polygons (0..256), from 4 slices per row.
static const uint8_t* polyCover(const uint8_t* p, int y, int x0, int x1, uint16_t* cov) {
    int nc = r16(p); p += 2;
    memset(cov + x0, 0, (x1 - x0) * 2);
    static float xs[64];
    static int8_t dir[64];
    for(int slice = 0; slice < 4; slice++) {
        float yy = y + (slice + .5f) / 4;
        int yq = (int)(yy * 8);            // corners are stored in eighths of a pixel
        int n = 0;
        const uint8_t* q = p;
        for(int c = 0; c < nc; c++) {
            int np = r16(q); q += 2;
            const uint8_t* last = q + 4 * (np - 1);
            int px = s16(last), py = s16(last + 2);
            for(int i = 0; i < np; i++, q += 4) {
                int cx = s16(q), cy = s16(q + 2);
                if((py <= yq) != (cy <= yq) && n < 64) {
                    float x = (px + (cx - px) * (yy * 8 - py) / (float)(cy - py)) / 8;
                    int8_t d = cy > py ? 1 : -1;
                    int j = n++;
                    while(j > 0 && xs[j - 1] > x) { xs[j] = xs[j - 1]; dir[j] = dir[j - 1]; j--; }
                    xs[j] = x; dir[j] = d;
                }
                px = cx; py = cy;
            }
        }
        int wind = 0;
        float from = 0;
        for(int i = 0; i < n; i++) {
            int before = wind;
            wind += dir[i];
            if(!before && wind) from = xs[i];
            else if(before && !wind) {
                float a = fmaxf(from, x0), b = fminf(xs[i], x1);
                if(b <= a) continue;
                int ia = (int)a, ib = (int)b;
                if(ia == ib) cov[ia] += (int)((b - a) * 64);
                else {
                    cov[ia] += (int)((ia + 1 - a) * 64);
                    for(int x = ia + 1; x < ib; x++) cov[x] += 64;
                    if(ib < x1) cov[ib] += (int)((b - ib) * 64);
                }
            }
        }
    }
    for(int c = 0; c < nc; c++) p += 2 + 4 * r16(p);
    return p;
}
static const uint8_t* skipPolys(const uint8_t* p) {
    int nc = r16(p); p += 2;
    for(int c = 0; c < nc; c++) p += 2 + 4 * r16(p);
    return p;
}

static inline void put(uint16_t& d, const Paint& t, int flags, int x, int y, int cover) {   // cover 0..256
    uint16_t col; int a;
    sample(t, x, y, col, a);
    a = a * cover >> 8;
    if(a <= 0) return;
    if(flags & 1) col = times(d, col);
    mix(d, col, a > 32 ? 32 : a);
}

static const uint8_t* glyphOf(const uint8_t* font, uint16_t ch) {
    int n = r16(font);
    for(int i = 0; i < n; i++) { const uint8_t* g = font + 2 + 16 * i; if(r16(g) == ch) return g; }
    return nullptr;
}

// The body of a live text: u16 font, i16 anchor x, i16 baseline, u8 align (0 left, 1 centre, 2 right),
// u8 length, u16 characters. E000 whole seconds, E001 tenth, E002 difference from the target, E003 last
// shot, E004 target, E005 status word, E006 status word in capitals. Returns the number of characters.
static int liveText(const uint8_t* body, const Live& v, uint16_t* out) {
    int n = 0;
    for(int i = 0; i < body[7]; i++) {
        uint16_t c = r16(body + 8 + 2 * i);
        char b[24];
        b[0] = 0;
        if(c == 0xE000) snprintf(b, sizeof(b), "%d", v.tenths / 10);
        else if(c == 0xE001) snprintf(b, sizeof(b), "%d", v.tenths % 10);
        else if(c == 0xE002) snprintf(b, sizeof(b), "%c%d.%d", v.diff < 0 ? '-' : '+', (v.diff < 0 ? -v.diff : v.diff) / 10, (v.diff < 0 ? -v.diff : v.diff) % 10);
        else if(c == 0xE003 && v.last >= 0) snprintf(b, sizeof(b), "%d.%d", v.last / 10, v.last % 10);
        else if(c == 0xE003) snprintf(b, sizeof(b), "-");
        else if(c == 0xE004 && v.target) snprintf(b, sizeof(b), "%d", v.target);
        else if(c == 0xE004) snprintf(b, sizeof(b), "-");
        else if(c == 0xE005 || c == 0xE006) snprintf(b, sizeof(b), "%s", v.status);
        else { if(n < LIVE_MAX) out[n++] = c; continue; }
        for(const char* p = b; *p && n < LIVE_MAX; p++) out[n++] = c == 0xE006 && *p >= 'a' && *p <= 'z' ? *p - 32 : *p;
    }
    return n;
}
// body of a record: what comes after its paint and clip
static const uint8_t* skipPolys(const uint8_t* p);
static const uint8_t* bodyOf(const uint8_t* s) {
    Paint t;
    const uint8_t* p = readPaint(s + 12, t);
    return s[3] & 2 ? skipPolys(p) : s[3] & 4 ? p + 6 : p;
}
static bool sameText(const uint8_t* s, const Live& a, const Live& b) {
    uint16_t x[LIVE_MAX], y[LIVE_MAX];
    const uint8_t* body = bodyOf(s);
    int n = liveText(body, a, x);
    return n == liveText(body, b, y) && !memcmp(x, y, n * 2);
}

static void shapeLine(const uint8_t* s, int y, uint16_t* line, int x0, int x1, const Live& live) {   // line[0] is pixel x0
    Box b = boxOf(s);
    if(y < b.y0 || y >= b.y1) return;
    int from = b.x0 > x0 ? b.x0 : x0, to = b.x1 < x1 ? b.x1 : x1;
    if(to <= from) return;
    int type = s[2], flags = s[3];
    Paint t;
    const uint8_t* p = readPaint(s + 12, t);
    static uint16_t cov[SW + 1], clip[SW + 1];
    bool clipped = flags & 6;
    if(flags & 2) p = polyCover(p, y, from, to, clip);
    else if(flags & 4) {                                      // inside a circle
        float cx = q3(p), cy = q3(p + 2), r = q3(p + 4), dy = y + .5f - cy;
        p += 6;
        for(int x = from; x < to; x++) { float c = r + .5f - hypotf(x + .5f - cx, dy); clip[x] = c <= 0 ? 0 : c >= 1 ? 256 : (int)(c * 256); }
    }
    auto plot = [&](int x, int cover) {
        if(clipped) cover = cover * clip[x] >> 8;
        put(line[x - x0], t, flags, x, y, cover);
    };
    if(type == S_POLY) {
        polyCover(p, y, from, to, cov);
        if(!t.kind && !clipped && !(flags & 1)) {          // the common case, kept quick
            for(int x = from; x < to; x++) if(cov[x]) { int a = t.alpha * cov[x] >> 8; if(a) mix(line[x - x0], t.col, a > 32 ? 32 : a); }
        } else for(int x = from; x < to; x++) if(cov[x]) plot(x, cov[x]);
    } else if(type == S_ARC) {
        float cx = q3(p), cy = q3(p + 2), r = q3(p + 4), hw = q3(p + 6) / 2;
        float a0 = s16(p + 8) / 32.0f * (float)M_PI / 180, span = s16(p + 10) / 32.0f * (float)M_PI / 180;
        bool round = p[12]; float soft = fmaxf(.5f, p[13]);
        float dy = y + .5f - cy, in = fmaxf(0.0f, r - hw - soft), out = r + hw + soft;
        if(fabsf(dy) > out) return;
        float e0x = cx + r * sinf(a0), e0y = cy - r * cosf(a0), e1x = cx + r * sinf(a0 + span), e1y = cy - r * cosf(a0 + span);
        const float TAU_ = 2 * (float)M_PI;
        for(int x = from; x < to; x++) {
            float dx = x + .5f - cx, d2 = dx * dx + dy * dy;
            if(d2 < in * in || d2 > out * out) continue;
            float a = atan2f(dx, -dy) - a0;
            while(a < 0) a += TAU_;
            while(a >= TAU_) a -= TAU_;
            float d = sqrtf(d2), edge;
            if(span >= TAU_ - .002f || a <= span) edge = hw - fabsf(d - r);
            else if(round) edge = hw - fminf(hypotf(x + .5f - e0x, y + .5f - e0y), hypotf(x + .5f - e1x, y + .5f - e1y));
            else edge = fminf(hw - fabsf(d - r), -fminf(a - span, TAU_ - a) * d);
            float c = .5f + edge / (2 * soft);
            if(c > 0) plot(x, c >= 1 ? 256 : (int)(c * 256));
        }
    } else if(type == S_DOT) {
        float cx = q3(p), cy = q3(p + 2), r = q3(p + 4), dy = y + .5f - cy, out = r + .5f;
        if(fabsf(dy) >= out) return;
        float reach = sqrtf(out * out - dy * dy), solid = r > .5f && fabsf(dy) < r - .5f ? sqrtf((r - .5f) * (r - .5f) - dy * dy) : 0;
        int a = (int)(cx - reach), b = (int)(cx + reach) + 1;
        for(int x = a > from ? a : from; x < (b < to ? b : to); x++) {
            float dx = fabsf(x + .5f - cx);
            if(dx < solid) plot(x, 256);
            else { float c = out - sqrtf(dx * dx + dy * dy); if(c > 0) plot(x, c >= 1 ? 256 : (int)(c * 256)); }
        }
    } else if(type == S_LINE) {                              // thick line through many points, round joints
        float hw = q3(p) / 2, out = hw + .5f, py = y + .5f;
        int n = r16(p + 2);
        const uint8_t* q = p + 4;
        memset(cov + from, 0, (to - from) * 2);
        for(int i = 0; i + 1 < n; i++, q += 4) {
            float ax = q3(q), ay = q3(q + 2), bx = q3(q + 4), by = q3(q + 6);
            if(py < fminf(ay, by) - out || py > fmaxf(ay, by) + out) continue;
            float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
            int lo = (int)(fminf(ax, bx) - out), hi = (int)(fmaxf(ax, bx) + out) + 1;
            for(int x = lo > from ? lo : from; x < (hi < to ? hi : to); x++) {
                float u = l > 0 ? ((x + .5f - ax) * dx + (py - ay) * dy) / l : 0;
                u = u < 0 ? 0 : u > 1 ? 1 : u;
                float ex = x + .5f - ax - u * dx, ey = py - ay - u * dy, d2 = ex * ex + ey * ey;
                if(d2 >= out * out) continue;
                float c = out - sqrtf(d2);
                int v = c >= 1 ? 256 : (int)(c * 256);
                if(v > cov[x]) cov[x] = v;
            }
        }
        for(int x = from; x < to; x++) if(cov[x]) plot(x, cov[x]);
    } else if(type == S_TEXT || type == S_LIVE) {
        const uint8_t* font = fontAt(r16(p));
        float pen = s16(p + 2);
        int base = s16(p + 4), len = p[6];
        uint16_t txt[LIVE_MAX];
        if(type == S_LIVE) {
            len = liveText(p, live, txt);
            if(p[6]) {
                float w = 0;
                for(int i = 0; i < len; i++) { const uint8_t* g = glyphOf(font, txt[i]); if(g) w += r16(g + 10) / 16.0f; }
                pen = roundf(pen - (p[6] == 1 ? w / 2 : w));
            }
        }
        for(int i = 0; i < len; i++) {
            const uint8_t* g = glyphOf(font, type == S_LIVE ? txt[i] : r16(p + 7 + 2 * i));
            if(!g) continue;
            int gx = (int)lroundf(pen) + s16(g + 2), row = y - (base + s16(g + 4)), w = r16(g + 6), h = r16(g + 8);
            pen += r16(g + 10) / 16.0f;
            if(row < 0 || row >= h || gx >= to || gx + w <= from) continue;
            const uint8_t* rows = DATA + r32(g + 12);
            const uint8_t* q = rows + r32(rows + 4 * row);
            for(int n = 0; n < w; q++) {
                int run = (q[0] >> 4) + 1, a = q[0] & 15;
                if(a) for(int x = gx + n > from ? gx + n : from; x < (gx + n + run < to ? gx + n + run : to); x++) plot(x, a * 256 / 15);
                n += run;
            }
        }
    } else if(type == S_NEEDLE) {
        const uint8_t* img = imageAt(p[0]);                 // i16 x y w h, u8 bytes per pixel, pixels
        float ax = q3(p + 1), ay = q3(p + 3), deg = s16(p + 5) / 64.0f;
        int px = s16(img), py = s16(img + 2), w = s16(img + 4), h = s16(img + 6), bpp = img[8];
        const uint8_t* data = img + 9;
        float sn = sinf(deg * (float)M_PI / 180), cs = cosf(deg * (float)M_PI / 180);
        float dy = y + .5f - ay, dx = from + .5f - ax;
        float u = dx * cs + dy * sn - px - .5f, v = -dx * sn + dy * cs - py - .5f;
        for(int x = from; x < to; x++, u += cs, v -= sn) {
            if(u <= -1 || v <= -1 || u >= w || v >= h) continue;
            int iu = (int)floorf(u), iv = (int)floorf(v), fu = (u - iu) * 16, fv = (v - iv) * 16;
            int a = 0, rr = 0, gg = 0, bb = 0;
            for(int k = 0; k < 4; k++) {
                int xx = iu + (k & 1), yy = iv + (k >> 1);
                if(xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                int q = (k & 1 ? fu : 16 - fu) * (k >> 1 ? fv : 16 - fv);
                const uint8_t* c = data + (yy * w + xx) * bpp;
                int pa = c[bpp - 1] * q;
                a += pa;
                if(bpp == 4) { rr += c[0] * (pa >> 8); gg += c[1] * (pa >> 8); bb += c[2] * (pa >> 8); }
            }
            if(a < 2048) continue;
            uint16_t col = 0;
            if(bpp == 4) {
                int d = a >> 8;
                int cr = rr / d, cg = gg / d, cb = bb / d;
                col = ((cr > 255 ? 255 : cr) >> 3) << 11 | ((cg > 255 ? 255 : cg) >> 2) << 5 | ((cb > 255 ? 255 : cb) >> 3);
            }
            int al = ((a >> 8) * t.alpha) >> 8;
            mix(line[x - x0], col, al > 32 ? 32 : al);
        }
    } else if(type == S_SHINE) {                            // soft glass shine, 160 x 120, added on top
        const uint8_t* g = imageAt(p[0]) + 9 + (y / 2) * 160;
        for(int x = from; x < to; x++) {
            int v = (g[x / 2] * t.alpha) >> 5;
            if(v < 4) continue;
            uint16_t c = line[x - x0];
            int cr = (c >> 11) + (v >> 3), cg = ((c >> 5) & 63) + (v >> 2), cb = (c & 31) + (v >> 3);
            line[x - x0] = (cr > 31 ? 31 : cr) << 11 | (cg > 63 ? 63 : cg) << 5 | (cb > 31 ? 31 : cb);
        }
    } else if(type == S_BITMAP) {
        const uint8_t* bm = bitmapAt(r16(p));                // u16 w h, u32 rows[h], runs (len, alpha, colour)
        int ox = s16(p + 2), row = y - s16(p + 4), w = r16(bm), h = r16(bm + 2);
        if(row < 0 || row >= h) return;
        const uint8_t* q = bm + r32(bm + 8 + 4 * row);
        bool single = r16(bm + 6);
        for(int n = 0; n < w; q += single ? 1 : 4) {
            int run = single ? (q[0] >> 4) + 1 : q[0], a = single ? ((q[0] & 15) * 32 + 7) / 15 : q[1];
            if(a) {
                Paint one = {0, a * t.alpha >> 5, (uint16_t)(single ? r16(bm + 4) : r16(q + 2)), 0, 0, 0, 0, 0, nullptr};
                for(int x = ox + n > from ? ox + n : from; x < (ox + n + run < to ? ox + n + run : to); x++)
                    put(line[x - x0], one, flags, x, y, clipped ? clip[x] : 256);
            }
            n += run;
        }
    }
}

// ---------- the screen ----------
template <class Out> static void compose(Box r, const Frame& f, Out out) {
    static uint16_t line[SW];
    for(int y = r.y0; y < r.y1; y++) {
        const uint8_t* p = bgBuf + y * SW;
        for(int x = r.x0; x < r.x1; x++) line[x - r.x0] = pal[p[x]];
        for(int i = 0; i < f.n; i++) shapeLine(f.s[i], y, line, r.x0, r.x1, f.live);
        out(y, r.x0, r.x1, line);
    }
}
static Box dirt[MAXD + 1];
static int nDirt;
static int area(const Box& r) { return (r.x1 - r.x0) * (r.y1 - r.y0); }
static void touched(Box r) {
    if(r.x1 <= r.x0 || r.y1 <= r.y0) return;
    for(int i = 0; i < nDirt; i++) {                 // join boxes when drawing them as one costs no more
        Box u = {r.x0 < dirt[i].x0 ? r.x0 : dirt[i].x0, r.y0 < dirt[i].y0 ? r.y0 : dirt[i].y0, r.x1 > dirt[i].x1 ? r.x1 : dirt[i].x1, r.y1 > dirt[i].y1 ? r.y1 : dirt[i].y1};
        if(area(u) <= area(r) + area(dirt[i])) { r = u; dirt[i] = dirt[--nDirt]; i = -1; }
    }
    dirt[nDirt++] = r;
    if(nDirt > MAXD) {                               // too many small pieces: join the two that waste least
        int a = 0, b = 1, best = 1 << 30;
        for(int i = 0; i < nDirt; i++) for(int j = i + 1; j < nDirt; j++) {
            Box u = {dirt[i].x0 < dirt[j].x0 ? dirt[i].x0 : dirt[j].x0, dirt[i].y0 < dirt[j].y0 ? dirt[i].y0 : dirt[j].y0, dirt[i].x1 > dirt[j].x1 ? dirt[i].x1 : dirt[j].x1, dirt[i].y1 > dirt[j].y1 ? dirt[i].y1 : dirt[j].y1};
            int waste = area(u) - area(dirt[i]) - area(dirt[j]);
            if(waste < best) { best = waste; a = i; b = j; }
        }
        Box u = {dirt[a].x0 < dirt[b].x0 ? dirt[a].x0 : dirt[b].x0, dirt[a].y0 < dirt[b].y0 ? dirt[a].y0 : dirt[b].y0, dirt[a].x1 > dirt[b].x1 ? dirt[a].x1 : dirt[b].x1, dirt[a].y1 > dirt[b].y1 ? dirt[a].y1 : dirt[b].y1};
        dirt[a] = u; dirt[b] = dirt[--nDirt];
    }
}
// a ring that only grew needs just the new piece
static bool grown(const uint8_t* a, const uint8_t* b) {
    if(a[2] != S_ARC || b[2] != S_ARC || a[3] != b[3] || (a[3] & 2) || a[12] || b[12]) return false;
    if(memcmp(a + 12, b + 12, 4)) return false;                 // same flat paint
    const uint8_t *p = a + 16, *q = b + 16;
    if(memcmp(p, q, 10)) return false;                          // centre, radius, width, start
    float s0 = s16(p + 10) / 32.0f, s1 = s16(q + 10) / 32.0f;
    if(s0 < 60 || s1 < 60) return false;
    float start = s16(p + 8) / 32.0f, lo = start + fminf(s0, s1) - 3, hi = start + fmaxf(s0, s1) + 1;
    float cx = q3(p), cy = q3(p + 2), r = q3(p + 4), pad = q3(p + 6) / 2 + p[13] + 3;
    Box box = {SW, SH, 0, 0};
    for(int k = 0; k <= 8; k++) {
        float g = (lo + (hi - lo) * k / 8) * (float)M_PI / 180, x = cx + r * sinf(g), y = cy - r * cosf(g);
        if((int)(x - pad) < box.x0) box.x0 = (int)(x - pad);
        if((int)(y - pad) < box.y0) box.y0 = (int)(y - pad);
        if((int)(x + pad) + 1 > box.x1) box.x1 = (int)(x + pad) + 1;
        if((int)(y + pad) + 1 > box.y1) box.y1 = (int)(y + pad) + 1;
    }
    if(box.x0 < 0) box.x0 = 0;
    if(box.y0 < 0) box.y0 = 0;
    if(box.x1 > SW) box.x1 = SW;
    if(box.y1 > SH) box.y1 = SH;
    touched(box);
    return true;
}
// fills dirt[] with the places where two frames differ
static void changes(const Frame& before, const Frame& now) {
    nDirt = 0;
    static bool used[MAXL];
    memset(used, 0, sizeof(used));
    int next = 0;
    static const uint8_t* left[MAXL];
    int nLeft = 0;
    for(int i = 0; i < now.n; i++) {
        const uint8_t* s = now.s[i];
        int found = -1;
        for(int k = 0; k < before.n; k++) {
            int j = (next + k) % before.n;
            const uint8_t* o = before.s[j];
            if(!used[j] && (o == s || (r16(o) == r16(s) && !memcmp(o, s, r16(s))))
               && (s[2] != S_LIVE || sameText(s, before.live, now.live))) { found = j; break; }
        }
        if(found >= 0) { used[found] = true; next = found + 1; }
        else left[nLeft++] = s;
    }
    for(int i = 0; i < nLeft; i++) {
        bool done = false;
        for(int j = 0; j < before.n && !done; j++) if(!used[j] && grown(before.s[j], left[i])) used[j] = done = true;
        if(!done) touched(boxOf(left[i]));
    }
    for(int j = 0; j < before.n; j++) if(!used[j]) touched(boxOf(before.s[j]));
}

// ---------- the recorded moment that belongs to a real one ----------
// Looks are recorded with orange from 27 s, the target at 30 s and red from 33 s. The timer's own times
// are laid over those, so rings, marks and colours fit any recipe. Returns tenths, 0..RUNF-1.
static int moment(float t, float orange, float target, float red) {
    if(target <= orange || target >= red) target = 0;        // fixed colours that don't surround the target
    float at[4] = {0, orange, target, red}, rec[4] = {0, 27, 30, 33};
    int n = 1;
    for(int i = 1; i < 4; i++) if(at[i] > at[n - 1]) { at[n] = at[i]; rec[n] = rec[i]; n++; }
    int k = 0;
    while(k < n && t >= at[k]) k++;                  // k = first point after t
    float r = k == 0 ? 0 : k == n ? rec[n - 1] + t - at[n - 1]
            : rec[k - 1] + (t - at[k - 1]) * (rec[k] - rec[k - 1]) / (at[k] - at[k - 1]);
    int i = (int)(r * 10 + .001f);
    return i < 0 ? 0 : i >= RUNF ? RUNF - 1 : i;
}
static int zoneAt(int i) { return i > 330 ? 2 : i >= 270 ? 1 : 0; }

// Is this data safe to draw? Checks the tables a damaged or foreign file would break first.
static bool usable(const uint8_t* d, size_t len) {
    auto in = [&](uint32_t off, uint32_t n) { return off <= len && n <= len - off; };
    if(len < 16 || memcmp(d, "LKS1", 4) || r16(d + 4) != 1) return false;
    uint32_t n = 1 + r16(d + 6) + r16(d + 8) + r16(d + 10);
    if(!in(16, 4 * n)) return false;
    for(uint32_t i = 0; i < n; i++) if(!in(r32(d + 16 + 4 * i), 2)) return false;
    uint32_t at = r32(d + 16);
    if(!in(at, 68)) return false;
    const uint8_t* k = d + at;
    int nbg = k[37], nch = r16(k + 38);
    if(!nch || !in(at + 68, 16 * nch) || nbg < 1 || nbg > 3 || !in(r32(k + 64), 0)) return false;
    for(int i = 0; i < 3; i++) if(k[34 + i] >= nbg) return false;
    for(int i = 0; i < nbg; i++) if(r32(k + 44 + 8 * i) < 516 || !in(r32(k + 40 + 8 * i), r32(k + 44 + 8 * i))) return false;
    for(int i = 0; i < nch; i++) {
        const uint8_t* e = k + 68 + 16 * i;
        if(!in(r32(e), r32(e + 4)) || r32(e + 8) > (uint32_t)CHUNK_MAX || (i == 0 && r32(e + 12))) return false;
    }
    return true;
}

}  // namespace LookDraw
