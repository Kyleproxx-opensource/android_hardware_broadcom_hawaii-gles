/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Walks the control lists of a job before the GPU does. The GPU uses physical addresses and nothing
 * stops it from writing anywhere, so a job with a wrong address can take the whole phone down.
 */
#define LOG_TAG "GLES"
#include <stdint.h>
#include <string.h>

#include <log/log.h>

#include "cl_check.h"

extern "C" void *rtos_hw_unaddr(uint32_t phys);

namespace {

/* Finding an address takes long, and most of them are in the same few pages. Nothing is freed while
 * a job is checked. */
struct Pages {
    uint32_t phys[64];
    uint8_t *virt[64];

    Pages() { memset(this, 0, sizeof(*this)); }

    const uint8_t *find(uint32_t addr) {
        uint32_t page = addr & ~4095u, i = addr >> 12 & 63;
        if (!page)
            return NULL;
        if (phys[i] != page) {
            uint8_t *v = (uint8_t *)rtos_hw_unaddr(page);
            if (!v)
                return (const uint8_t *)rtos_hw_unaddr(addr);
            phys[i] = page;
            virt[i] = v;
        }
        return virt[i] + (addr - page);
    }
};

struct Checker {
    uint32_t binAddr, binSize;
    bool verbose, ok;
    Pages pages;

    void bad(const char *what, uint32_t phys) {
        ALOGE("job: bad %s 0x%08x", what, phys);
        ok = false;
    }

    /* memory of ours, that is continuous for "size" bytes */
    const uint8_t *mem(const char *what, uint32_t phys, uint32_t size) {
        const uint8_t *first = pages.find(phys);
        const uint8_t *last = size ? pages.find(phys + size - 1) : first;
        if (verbose)
            ALOGI("job:   %s 0x%08x + %u", what, phys, size);
        if (!phys || !first || !last || last != first + (size ? size - 1 : 0)) {
            bad(what, phys);
            return NULL;
        }
        return first;
    }

    bool inBin(uint32_t phys, uint32_t size) {
        return phys >= binAddr && size <= binSize && phys - binAddr <= binSize - size;
    }
};

uint32_t word(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

uint16_t half(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

/* sizes of the instructions with their opcode; 0 is not an instruction for these lists */
int sizeOf(uint8_t op)
{
    switch (op) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8:
    case 18: case 19: case 24: case 25: return 1;
    case 56: return 2;
    case 100: case 115: return 3;
    case 96: return 4;
    case 16: case 17: case 20: case 26: case 27: case 64: case 65: case 66:
    case 97: case 98: case 99: case 101: case 103: return 5;
    case 28: case 29: return 7;
    case 102: case 104: case 105: case 106: return 9;
    case 33: return 10;
    case 113: return 11;
    case 32: case 114: return 14;
    case 112: return 16;
    }
    return 0;
}

void checkCode(Checker &c, const char *what, uint32_t phys)
{
    const uint8_t *code = c.mem(what, phys, 16);
    /* has to have an end: signal 3 in the top four bits */
    for (int i = 0; code && i < 4096; i++) {
        const uint8_t *ins = c.pages.find(phys + i * 8);
        if (!ins)
            break;
        if (c.verbose)
            ALOGI("job:     %08x %08x", word(ins), word(ins + 4));
        if (ins[7] >> 4 == 3)
            return;
    }
    if (code)
        c.bad("end of code", phys);
}

void checkGlShader(Checker &c, uint32_t arg)
{
    int attributes = arg & 7 ? arg & 7 : 8;
    const uint8_t *r = c.mem("shader record", arg & ~15u, 36 + attributes * 8);
    if (!r)
        return;
    if (c.verbose)
        ALOGI("job:   flags %x, uniforms %u varyings %u, vertex %x %u, coordinates %x %u", half(r),
              r[2], r[3], r[14], r[15], r[26], r[27]);
    checkCode(c, "fragment code", word(r + 4));
    checkCode(c, "vertex code", word(r + 16));
    checkCode(c, "coordinate code", word(r + 28));
    static const char *names[] = { "fragment uniforms", "vertex uniforms", "coordinate uniforms" };
    for (int i = 0; i < 3; i++) {
        const uint8_t *u = c.mem(names[i], word(r + 8 + i * 12), 4);
        for (int k = 0; u && c.verbose && k < 8; k++)
            ALOGI("job:     %08x", word(u + k * 4));
    }
    for (int i = 0; i < attributes; i++) {
        const uint8_t *a = r + 36 + i * 8;
        const uint8_t *data = c.mem("attribute", word(a), a[4] + 1);
        for (int k = 0; data && c.verbose && k < 6; k++)
            ALOGI("job:     %08x", word(data + k * 4));
        if (c.verbose)
            ALOGI("job:     size %u, stride %u, vertex offset %u, coordinate offset %u", a[4] + 1,
                  a[5], a[6], a[7]);
    }
}

void walk(Checker &c, uint32_t begin, uint32_t end, bool render)
{
    uint32_t pos = begin;
    int subs = 0;
    for (int n = 0; pos != end; n++) {
        const uint8_t *p = c.pages.find(pos);
        if (!p || n > 200000)
            return c.bad(render ? "place in the render list" : "place in the bin list", pos);
        uint8_t op = p[0];
        int size = sizeOf(op);
        if (!size || !c.pages.find(pos + size - 1)) {
            ALOGE("job: instruction %u in the %s list", op, render ? "render" : "bin");
            return c.bad("instruction", pos);
        }
        /* the tiles of the renderer are all alike */
        bool verbose = c.verbose;
        if (render && op != 113 && op != 114 && n > 40)
            c.verbose = false;
        if (c.verbose) {
            char hex[64] = "";
            for (int i = 1; i < size; i++)
                snprintf(hex + (i - 1) * 3, 4, " %02x", p[i]);
            ALOGI("job: %08x %s %u%s", pos, render ? "render" : "bin", op, hex);
        }
        switch (op) {
        case 16:
            pos = word(p + 1);
            c.verbose = verbose;
            continue;
        case 17:            /* the binner writes these */
            subs++;
            if (!c.inBin(word(p + 1), 32))
                c.bad("tile list", word(p + 1));
            break;
        case 26: case 27:
            c.mem("full tile", word(p + 1) & ~15u, 1);
            break;
        case 28: case 29:
            if (p[1] & 7)
                c.mem(op == 28 ? "store" : "load", word(p + 3) & ~15u, 1);
            break;
        case 32:
            c.mem("indices", word(p + 6), word(p + 2) * (p[1] & 0x10 ? 2 : 1));
            break;
        case 64:
            checkGlShader(c, word(p + 1));
            break;
        case 65: {
            const uint8_t *r = c.mem("shader record", word(p + 1) & ~15u, 16);
            if (r) {
                checkCode(c, "fragment code", word(r + 4));
                c.mem("vertices", word(r + 12), r[1]);
            }
            break;
        }
        case 112: {
            uint32_t tiles = p[13] * p[14];
            if (!tiles || !c.inBin(word(p + 1), word(p + 5)) || word(p + 5) < tiles * 32)
                c.bad("memory for tile lists", word(p + 1));
            if (!c.inBin(word(p + 9), tiles * 48))
                c.bad("tile states", word(p + 9));
            break;
        }
        case 113: {
            uint32_t bytes = (p[9] >> 2 & 3) == 1 ? 4 : 2;
            c.mem("frame buffer", word(p + 1), half(p + 5) * half(p + 7) * bytes);
            break;
        }
        }
        c.verbose = verbose;
        if (op == 0)
            return c.bad(render ? "halt in the render list" : "halt in the bin list", pos);
        pos += size;
    }
    if (c.verbose && render)
        ALOGI("job: %d tile lists", subs);
}

}

bool cl_check(const uint32_t args[4], uint32_t binAddr, uint32_t binSize, bool verbose)
{
    Checker c = { binAddr, binSize, verbose, true };
    walk(c, args[0], args[1], false);
    walk(c, args[2], args[3], true);
    return c.ok;
}
