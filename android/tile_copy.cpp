/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Copies between images, most of all from the rows of an application to the tiles of the GPU and
 * back. The driver's own way does it pixel by pixel.
 *
 * The GPU has 64 bytes for each small tile of 4x4 (32 bit), 8x4 (16 bit) or 8x8 (8 bit) pixels, row
 * by row. 4x4 of those make 1 KiB, and 2x2 of that 4 KiB. These go from left to right and in the
 * next row of tiles from right to left. Small images only have the small tiles, row by row.
 */
#include <arm_neon.h>
#include <stdlib.h>
#include <string.h>

#include "tile_copy.h"

#define FORMAT_TYPE_MASK (IMAGE_FORMAT_COMP_MASK | IMAGE_FORMAT_PIXEL_SIZE_MASK \
                          | IMAGE_FORMAT_PIXEL_TYPE_MASK | IMAGE_FORMAT_PIXEL_LAYOUT_MASK)

namespace {

struct Tiles {
    uint8_t *base;
    unsigned across;            /* small tiles in a row */
    unsigned rowBytes, rows;    /* of a small tile */
    unsigned bytes;             /* of a pixel */
    bool big;
};

inline uint8_t *smallTile(const Tiles &t, unsigned x, unsigned y)
{
    if (!t.big)
        return t.base + (y * t.across + x) * 64;
    unsigned wide = t.across >> 3, bx = x >> 3, by = y >> 3;
    /* the order of the four quarters, two bits for each */
    unsigned order = by & 1 ? 2 | 1 << 2 | 3 << 4 | 0 << 6 : 0 | 3 << 2 | 1 << 4 | 2 << 6;
    if (by & 1)
        bx = wide - 1 - bx;
    unsigned quarter = order >> ((x >> 2 & 1) + (y >> 2 & 1) * 2) * 2 & 3;
    return t.base + (((by * wide + bx) << 6) + (quarter << 4) + (y & 3) * 4 + (x & 3)) * 64;
}

template <bool toTiles>
inline void bytesOf(uint8_t *tile, uint8_t *row, unsigned n)
{
    if (toTiles)
        memcpy(tile, row, n);
    else
        memcpy(row, tile, n);
}

/* one small tile, and rows that are "stride" apart */
template <bool toTiles>
inline void whole(uint8_t *tile, uint8_t *row, int stride, unsigned rows)
{
    if (rows == 4) {
        if (toTiles) {
            uint8x16_t a = vld1q_u8(row), b = vld1q_u8(row + stride),
                       c = vld1q_u8(row + 2 * stride), d = vld1q_u8(row + 3 * stride);
            vst1q_u8(tile, a);
            vst1q_u8(tile + 16, b);
            vst1q_u8(tile + 32, c);
            vst1q_u8(tile + 48, d);
        } else {
            uint8x16_t a = vld1q_u8(tile), b = vld1q_u8(tile + 16), c = vld1q_u8(tile + 32),
                       d = vld1q_u8(tile + 48);
            vst1q_u8(row, a);
            vst1q_u8(row + stride, b);
            vst1q_u8(row + 2 * stride, c);
            vst1q_u8(row + 3 * stride, d);
        }
        return;
    }
    for (unsigned i = 0; i < 8; i++, row += stride, tile += 8) {
        if (toTiles)
            vst1_u8(tile, vld1_u8(row));
        else
            vst1_u8(row, vld1_u8(tile));
    }
}

/* "h" rows at y, all in the same row of small tiles */
template <bool toTiles>
void strip(const Tiles &t, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t *row,
           int stride)
{
    unsigned ty = y / t.rows, top = y % t.rows;
    unsigned at = x * t.bytes, end = at + w * t.bytes;
    while (at < end) {
        unsigned tx = at / t.rowBytes, left = at % t.rowBytes;
        unsigned n = t.rowBytes - left;
        if (n > end - at)
            n = end - at;
        uint8_t *tile = smallTile(t, tx, ty);
        if (n == t.rowBytes && h == t.rows) {
            whole<toTiles>(tile, row, stride, t.rows);
        } else {
            for (unsigned i = 0; i < h; i++)
                bytesOf<toTiles>(tile + (top + i) * t.rowBytes + left, row + (int)i * stride, n);
        }
        row += n;
        at += n;
    }
}

struct Change {
    bool swap;          /* red and blue */
    bool opaque;        /* there was no alpha */
    unsigned from, to;  /* bytes of a pixel */
};

/* "in" may be "out" if the size is the same */
void change(uint8_t *out, const uint8_t *in, unsigned n, const Change &c)
{
    for (; n >= 8; n -= 8, in += 8 * c.from, out += 8 * c.to) {
        uint8x8x4_t p;
        if (c.from == 4) {
            p = vld4_u8(in);
        } else {
            uint8x8x3_t q = vld3_u8(in);
            p.val[0] = q.val[0];
            p.val[1] = q.val[1];
            p.val[2] = q.val[2];
        }
        if (c.swap) {
            uint8x8_t r = p.val[0];
            p.val[0] = p.val[2];
            p.val[2] = r;
        }
        if (c.opaque)
            p.val[3] = vdup_n_u8(255);
        if (c.to == 4) {
            vst4_u8(out, p);
        } else {
            uint8x8x3_t q = { { p.val[0], p.val[1], p.val[2] } };
            vst3_u8(out, q);
        }
    }
    for (; n; n--, in += c.from, out += c.to) {
        uint8_t p[4] = { in[0], in[1], in[2], c.opaque ? (uint8_t)255 : in[3] };
        if (c.swap) {
            p[0] = in[2];
            p[2] = in[0];
        }
        memcpy(out, p, c.to);
    }
}

unsigned bytesOfPixel(KHRN_IMAGE_FORMAT_T f)
{
    switch (f & IMAGE_FORMAT_PIXEL_SIZE_MASK) {
    case IMAGE_FORMAT_8: return 1;
    case IMAGE_FORMAT_16: return 2;
    case IMAGE_FORMAT_24: return 3;
    case IMAGE_FORMAT_32: return 4;
    }
    return 0;
}

/* red, green and blue of a byte each, and perhaps alpha after them */
bool plain(KHRN_IMAGE_FORMAT_T f)
{
    if ((f & IMAGE_FORMAT_PIXEL_TYPE_MASK) != IMAGE_FORMAT_COLOR || !(f & IMAGE_FORMAT_RGB))
        return false;
    unsigned size = f & IMAGE_FORMAT_PIXEL_SIZE_MASK;
    return size == IMAGE_FORMAT_24 || (size == IMAGE_FORMAT_32 && !(f & IMAGE_FORMAT_XA));
}

bool tiles(const KHRN_IMAGE_WRAP_T *w, Tiles *t)
{
    if (khrn_image_is_rso(w->format))
        return false;
    t->base = (uint8_t *)w->storage;
    t->bytes = bytesOfPixel(w->format);
    t->rowBytes = t->bytes == 1 ? 8 : 16;
    t->rows = t->bytes == 1 ? 8 : 4;
    t->across = w->stride / t->rowBytes;
    t->big = khrn_image_is_tformat(w->format);
    return true;
}

inline uint8_t *rowOf(const KHRN_IMAGE_WRAP_T *w, unsigned x, unsigned y)
{
    return (uint8_t *)w->storage + (int)y * w->stride + x * bytesOfPixel(w->format);
}

} // namespace

bool khrn_tile_copy_region(KHRN_IMAGE_WRAP_T *dst, uint32_t dx, uint32_t dy, uint32_t w,
                           uint32_t h, const KHRN_IMAGE_WRAP_T *src, uint32_t sx, uint32_t sy)
{
    if (!khrn_image_is_uncomp(src->format) || !khrn_image_is_uncomp(dst->format)
            || dst->storage == src->storage)
        return false;
    const int layout = IMAGE_FORMAT_MEM_LAYOUT_MASK;
    bool same = (src->format & ~layout) == (dst->format & ~layout);
    Change c = { false, false, bytesOfPixel(src->format), bytesOfPixel(dst->format) };
    if (!c.from || !c.to)
        return false;
    if (!same) {
        const int premultiplied = IMAGE_FORMAT_PRE | IMAGE_FORMAT_LIN;
        if (!plain(src->format) || !plain(dst->format)
                || (src->format & premultiplied) != (dst->format & premultiplied))
            return false;
        c.swap = (src->format ^ dst->format) & IMAGE_FORMAT_XRGBX;
        c.opaque = !(src->format & IMAGE_FORMAT_A) || !(dst->format & IMAGE_FORMAT_A);
    }

    Tiles from, to;
    bool fromTiles = tiles(src, &from), toTiles = tiles(dst, &to);
    if ((fromTiles && c.from == 3) || (toTiles && c.to == 3))
        return false;
    bool direct = same && !(fromTiles && toTiles);
    uint8_t *between = NULL;
    int betweenStride = w * 4;
    if (!direct && !(between = (uint8_t *)malloc(betweenStride * 8)))
        return false;

    while (h) {
        /* as many rows as are in the same small tiles of both */
        unsigned n = fromTiles ? from.rows - sy % from.rows : 8;
        if (toTiles && to.rows - dy % to.rows < n)
            n = to.rows - dy % to.rows;
        if (n > h)
            n = h;
        uint8_t *in = NULL, *out = NULL;
        if (!fromTiles)
            in = rowOf(src, sx, sy);
        if (!toTiles)
            out = rowOf(dst, dx, dy);
        if (direct) {
            if (fromTiles)
                strip<false>(from, sx, sy, w, n, out, dst->stride);
            else if (toTiles)
                strip<true>(to, dx, dy, w, n, in, src->stride);
            else
                for (unsigned i = 0; i < n; i++)
                    memcpy(out + (int)i * dst->stride, in + (int)i * src->stride, w * c.to);
        } else {
            int inStride = src->stride, outStride = dst->stride;
            if (fromTiles) {
                strip<false>(from, sx, sy, w, n, between, betweenStride);
                in = between;
                inStride = betweenStride;
            }
            if (toTiles) {
                out = between;
                outStride = betweenStride;
            }
            for (unsigned i = 0; !same && i < n; i++)
                change(out + (int)i * outStride, in + (int)i * inStride, w, c);
            if (toTiles)
                strip<true>(to, dx, dy, w, n, between, betweenStride);
        }
        sy += n;
        dy += n;
        h -= n;
    }
    free(between);
    return true;
}
