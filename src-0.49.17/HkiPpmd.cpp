// HKI PPMd var. H chunk decoder.
//
// Independent decoder for the PPMd variant H model and original range
// decoder used by WinHKI/FlexCompress.  The model uses a byte arena with
// 12-byte allocation units and 6-byte states; the range coder is the
// original PPMdH Low/Range/Code coder (not the 7z variant).  All model
// state lives in HkiPpmModel; the active model pointer is set for the
// duration of one HkiPpmdDecode call.

#include "stdafx.h"
#include "HkiPpmd.h"
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

static const u16 hkiBinInit[16] = {
    15581, 7999, 22975, 18675, 24571, 21829, 25553, 23965,
    25761, 23228, 26162, 24657, 26870, 21659, 27594, 15024
};
static const u8 hkiExpEscape[16] = {
    0x19, 0x0e, 0x09, 0x07, 0x05, 0x05, 0x04, 0x04,
    0x04, 0x03, 0x03, 0x03, 0x02, 0x02, 0x02, 0x02
};

struct HkiPpmModel
{
    u8 *base;
    u32 size;
    u8 *pB48, *pB4C, *pB50;
    u32 freelist[38];
    u8 ac[140];
    u8 unitsz[38];
    u8 tab2[260];
    u8 tab3[260];
    u8 see[1376 + 8];
    u16 prob[16 + 2048 + 2048];
    u8 mask[260];
    u8 stamp, stamp2, hiFlag;
    u32 ec, f0, f4, low, code, range;
    u8 *minctx, *maxctx, *ctx3, *symstate;
    int stats, initEsc, orderFall, maxOrder;
    int fail;
};

static HkiPpmModel* M;

static u16 g16(const u8 *p) { return (u16)((u16)p[0] | ((u16)p[1] << 8)); }
static void s16(u8 *p, u16 v) { p[0]=(u8)(v&0xff); p[1]=(u8)((v>>8)&0xff); }
static u32 g32(const u8 *p) { return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24); }
static void s32(u8 *p, u32 v) { p[0]=(u8)v; p[1]=(u8)(v>>8); p[2]=(u8)(v>>16); p[3]=(u8)(v>>24); }

static u32 ref_of(u8 *p)
{
    if (!p) return 0;
    return (u32)(p - M->base) + 1;
}
static u8 *ptr_of(u32 r)
{
    if (!r) return (u8*)0;
    return M->base + (r - 1);
}
static void swap6(u8 *a, u8 *b)
{
    u8 t[6];
    memcpy(t, a, 6); memcpy(a, b, 6); memcpy(b, t, 6);
}

static void ppm_free_mem(void)
{
    if (M->base) {
        free(M->base);
        M->base = (u8 *)0;
        M->size = 0;
    }
}

static int ppm_set_mem(int mb)
{
    u32 need;
    if (mb <= 0)
        return 0;
    need = (u32)mb << 20;
    if (M->base && need == M->size)
        return 1;
    ppm_free_mem();
    M->base = (u8 *)calloc(1, need);
    if (!M->base)
        return 0;
    M->size = need;
    return 1;
}
static void ppm_init_alloc(void)
{
    int i, j, k, m, res;
    int v0, v1;
    memset(M->freelist, 0, sizeof(M->freelist));
    memset(M->unitsz, 0, sizeof(M->unitsz));
    M->pB4C = M->base + 12 * (M->size / 12);
    M->pB50 = M->base;
    M->pB48 = M->base + 196608;
    if (M->pB48 > M->pB4C)
        M->pB48 = M->pB4C;
    i = 0;
    v0 = 1;
    for (i = 0; i < 4; i++)
        M->unitsz[i] = (u8)(v0++);
    j = v0 + 1;
    for (; i < 8; i++, j += 2)
        M->unitsz[i] = (u8)j;
    k = j + 1;
    for (; i < 12; i++, k += 3)
        M->unitsz[i] = (u8)k;
    m = k + 1;
    for (; i < 38; i++, m += 4)
        M->unitsz[i] = (u8)m;
    res = 0;
    for (i = 0; i < 128; i++) {
        res += (M->unitsz[res] < i + 1);
        (M->ac + 1)[i] = (u8)res;
    }
    (void)v1;
}

static u8 *alloc_units(int a1)
{
    int v1 = M->ac[a1];
    u8 *v2;
    if (M->freelist[v1]) {
        v2 = ptr_of(M->freelist[v1]);
        M->freelist[v1] = g32(v2);
        return v2;
    } else {
        u8 *v4 = M->pB48;
        M->pB48 += 12 * (int)M->unitsz[v1];
        if (M->pB48 > M->pB4C) {
            if (M->pB50) {
                int i;
                for (i = 0; i < 128; i++) {
                    u8 *v6 = M->pB50;
                    s32(v6, M->freelist[37]);
                    M->freelist[37] = ref_of(v6);
                    M->pB50 += 1536;
                }
                M->pB50 = (u8 *)0;
            }
            M->pB48 -= 12 * (int)M->unitsz[v1];
            {
                int v7 = v1;
                u8 *v8;
                int v9, v11, v12, v13;
                u8 *v10;
                do {
                    if (++v7 == 38)
                        return (u8 *)0;
                } while (!M->freelist[v7]);
                v8 = ptr_of(M->freelist[v7]);
                M->freelist[v7] = g32(v8);
                v9 = (int)M->unitsz[v7] - (int)M->unitsz[v1];
                v10 = v8 + 12 * (int)M->unitsz[v1];
                v11 = M->ac[v9];
                if (v9 != (int)M->unitsz[v11]) {
                    v12 = v11 - 1;
                    s32(v10, M->freelist[v12]);
                    M->freelist[v12] = ref_of(v10);
                    v10 += 12 * (int)M->unitsz[v12];
                    v9 -= (int)M->unitsz[v12];
                }
                v13 = M->ac[v9];
                s32(v10, M->freelist[v13]);
                M->freelist[v13] = ref_of(v10);
                return v8;
            }
        } else {
            return v4;
        }
    }
}

static u8 *alloc_end_node(void)
{
    if (M->pB4C == M->pB48)
        return alloc_units(1);
    M->pB4C -= 12;
    return M->pB4C;
}

static u8 *grow_ctx(u8 *result, int a2)
{
    u8 *v2 = result;
    int v3 = M->ac[a2];
    u8 *v4;
    if ((int)(M->ac + 1)[a2] != v3) {
        v4 = alloc_units(a2 + 1);
        if (v4) {
            memcpy(v4, v2, (size_t)(12 * (int)M->unitsz[v3]));
            s32(v2, M->freelist[v3]);
            M->freelist[v3] = ref_of(v2);
        }
        return v4;
    }
    return result;
}

static u8 *resize_ctx_ptr(u8 *a1, int a2, int a3)
{
    int v4 = M->ac[a2];
    int v5 = M->ac[a3];
    if (v5 == v4)
        return a1;
    if (M->freelist[v5]) {
        u8 *v7 = ptr_of(M->freelist[v5]);
        u8 *v8 = v7;
        M->freelist[v5] = g32(v7);
        memcpy(v7, a1, (size_t)(12 * (int)M->unitsz[v5]));
        s32(a1, M->freelist[v4]);
        M->freelist[v4] = ref_of(a1);
        return v8;
    } else {
        int v9 = (int)M->unitsz[v5];
        int v10 = (int)M->unitsz[v4] - v9;
        u8 *v11 = a1 + 12 * v9;
        int v12 = (int)M->ac[v10];
        if (v10 != (int)M->unitsz[v12]) {
            int v13 = v12 - 1;
            s32(v11, M->freelist[v13]);
            M->freelist[v13] = ref_of(v11);
            v11 += 12 * (int)M->unitsz[v13];
            v10 -= (int)M->unitsz[v13];
        }
        {
            int v14 = M->ac[v10];
            s32(v11, M->freelist[v14]);
            M->freelist[v14] = ref_of(v11);
        }
        return a1;
    }
}

static void free_unit_entry(u8 *result, int a2)
{
    int v2 = M->ac[a2];
    s32(result, M->freelist[v2]);
    M->freelist[v2] = ref_of(result);
}

static void ppm_model_reset(void)
{
    u8 *v0;
    int v1, i, j, k, m, v4, v9, v13, v14;
    u8 *v5, *v6, *v7, *v8, *v15;

    M->fail = 0;
    ppm_init_alloc();
    v0 = alloc_end_node();
    if (!v0) {
        M->fail = 1;
        return;
    }
    M->ctx3 = v0;
    s16(v0, 0);
    s32(v0 + 8, 0);
    s16(v0, 256);
    s16(v0 + 2, 257);
    {
        u8 *st = alloc_units(128);
        if (!st) {
            M->fail = 1;
            return;
        }
        s32(v0 + 4, ref_of(st));
        M->ctx3 = v0;
        v1 = 0;
        M->hiFlag = 0;
        do {
            st[6 * v1 + 0] = (u8)v1;
            st[6 * v1 + 1] = 1;
            s32(st + 6 * v1 + 2, 0);
            v1++;
        } while (v1 < 256);
        v4 = 1;
        v5 = st;
        M->orderFall = 1;
        for (;;) {
            v6 = M->ctx3;
            v7 = alloc_end_node();
            if (!v7) {
                M->fail = 1;
                return;
            }
            M->ctx3 = v7;
            s32(v5 + 2, ref_of(M->ctx3));
            s16(M->ctx3, 1);
            s32(M->ctx3 + 8, ref_of(v6));
            if (v4 == M->maxOrder)
                break;
            v5 = M->ctx3 + 2;
            M->ctx3[2] = 0;
            M->ctx3[3] = 1;
            v4++;
        }
        v8 = M->ctx3;
        s16(v8, 0);
        M->minctx = ptr_of(g32(v8 + 8));
        M->maxctx = M->minctx;
    }
    for (v9 = 0; v9 < 128; v9++) {
        for (i = 0; i < 16; i++) {
            (M->prob + 16)[16 * v9 + i] = (u16)(0x4000 - (u16)(hkiBinInit[i] / (u16)(v9 + 2)));
        }
    }
    for (j = 0; j < 6; j++)
        (M->tab3 + 1)[j] = (u8)(2 * j);
    for (; j < 50; j++)
        (M->tab3 + 1)[j] = 12;
    for (; j < 256; j++)
        (M->tab3 + 1)[j] = 14;
    for (k = 0; k < 43; k++) {
        for (v13 = 0; v13 < 8; v13++) {
            v14 = 4 * v13;
            v15 = M->see + 32 * k + v14;
            v15[2] = 3;
            s16(v15, (u16)(8 * (4 * k + 10)));
            v15[3] = 3;
        }
    }
    M->see[2 + 32 * 43] = 7;
    for (m = 0; m < 4; m++)
        (M->tab2 + 1)[m] = (u8)m;
    for (; m < 12; m++)
        (M->tab2 + 1)[m] = (u8)(((m - 4) >> 1) + 4);
    for (; m < 44; m++)
        (M->tab2 + 1)[m] = (u8)(((m - 12) >> 2) + 8);
    for (; m < 256; m++)
        (M->tab2 + 1)[m] = (u8)(((m - 44) >> 3) + 16);
    memset(M->mask, 0, 256);
    M->stamp2 = 1;
    M->stamp = 1;
}
static u8 *recalc_ctx(u8 *a1)
{
    int v19 = (int)g16(a1);
    int v18 = v19 - 1;
    u8 *stats = ptr_of(g32(a1 + 4));
    u8 *p;
    int v4, v3, v17, v5;
    u8 *v6;
    u32 v9u;
    u16 v10u;
    int i = (int)(M->symstate - stats);
    while (i > 0) {
        swap6(stats + i, stats + i - 6);
        i -= 6;
    }
    stats[1] = (u8)(stats[1] + 4);
    s16(a1 + 2, (u16)(g16(a1 + 2) + 4));
    v3 = stats[1];
    v4 = (int)g16(a1 + 2) - v3;
    v17 = (M->orderFall != 0);
    stats[1] = (u8)((v17 + v3) >> 1);
    s16(a1 + 2, (u16)stats[1]);
    p = stats;
    do {
        p += 6;
        v4 -= p[1];
        v5 = (v17 + p[1]) >> 1;
        p[1] = (u8)v5;
        s16(a1 + 2, (u16)(g16(a1 + 2) + (u8)v5));
        if (p[1] > p[-5]) {
            u8 tmp[6];
            u8 *dst = p;
            memcpy(tmp, p, 6);
            do {
                memcpy(dst, dst - 6, 6);
                dst -= 6;
            } while (dst != stats && dst[-5] < tmp[1]);
            memcpy(dst, tmp, 6);
        }
        --v18;
    } while (v18);
    if (p[1] == 0) {
        do {
            ++v18;
            p -= 6;
        } while (p[1] == 0);
        v4 += v18;
        s16(a1, (u16)(g16(a1) - v18));
        if (g16(a1) != 1) {
            s16(a1 + 2, (u16)(g16(a1 + 2) + v4 - (v4 >> 1)));
            if (((g16(a1) + 1) >> 1) != ((v19 + 1) >> 1)) {
                s32(a1 + 4, ref_of(resize_ctx_ptr(stats, (v19 + 1) >> 1, (g16(a1) + 1) >> 1)));
            }
            M->symstate = ptr_of(g32(a1 + 4));
            return M->symstate;
        } else {
            v6 = stats;
            v9u = g32(v6);
            v10u = g16(v6 + 4);
            do {
                u32 b = (v9u >> 8) & 0xffU;
                b -= b >> 1;
                v9u = (v9u & 0xffff00ffU) | (b << 8);
                v4 >>= 1;
            } while (v4 > 1);
            free_unit_entry(v6, (v19 + 1) >> 1);
            M->symstate = a1 + 2;
            s32(a1 + 2, v9u);
            s16(a1 + 6, v10u);
            return (u8 *)0;
        }
    } else {
        s16(a1 + 2, (u16)(g16(a1 + 2) + v4 - (v4 >> 1)));
        if (((g16(a1) + 1) >> 1) != ((v19 + 1) >> 1)) {
            s32(a1 + 4, ref_of(resize_ctx_ptr(stats, (v19 + 1) >> 1, (g16(a1) + 1) >> 1)));
        }
        M->symstate = ptr_of(g32(a1 + 4));
        return M->symstate;
    }
}

static int update_model(int a1, u8 *a2);

static int update_after_symbol(void)
{
    u8 v11[6];
    u8 *v12 = (u8 *)0;
    int v16 = 0;
    u8 *v0;
    u8 *v13;
    u8 *v3;
    u8 *v4;
    u32 v14;
    int v15;

    memcpy(v11, M->symstate, 6);
    if (v11[1] < 0x1f) {
        v0 = ptr_of(g32(M->minctx + 8));
        if (v0) {
            if (g16(v0) == 1) {
                v12 = v0 + 2;
                v0[3] += (u8)(v0[3] < 0x20);
            } else {
                v12 = ptr_of(g32(v0 + 4));
                if (v12[0] != v11[0]) {
                    do {
                        v12 += 6;
                    } while (v12[0] != v11[0]);
                    if (v12[1] >= v12[-5]) {
                        swap6(v12, v12 - 6);
                        v12 -= 6;
                    }
                }
                if (v12[1] < 0x6c) {
                    v12[1] += 2;
                    s16(v0 + 2, (u16)(g16(v0 + 2) + 2));
                }
            }
        }
    }
    if (!M->orderFall) {
        if (update_model(2, (u8 *)0)) {
            M->maxctx = ptr_of(g32(v11 + 2));
            M->minctx = M->maxctx;
            return 1;
        }
        goto RESET;
    }
    if (--M->orderFall) {
        v13 = alloc_end_node();
        if (!v13) {
            goto RESET;
        }
        s16(v13, 0);
    } else {
        v13 = ptr_of(g32(v11 + 2));
        v16 = 1;
    }
    v3 = M->ctx3;
    if (g16(M->ctx3) == 0) {
        M->ctx3[2] = v11[0];
        s32(v3 + 4, ref_of(v13));
    }
    v4 = M->maxctx;
    v14 = g16(M->minctx);
    v15 = (int)g16(M->minctx + 2) - (int)v14 - ((int)v11[1] - 1);
    while (v4 != M->minctx) {
        u32 v5 = g16(v4);
        if (v5 == 1) {
            u8 *v7 = alloc_units(1);
            if (!v7) {
                goto RESET;
            }
            memcpy(v7, v4 + 2, 6);
            s32(v4 + 4, ref_of(v7));
            if (v7[1] >= 0x1e)
                v7[1] = 120;
            else
                v7[1] = (u8)(v7[1] * 2);
            s16(v4 + 2, (u16)((v14 > 3) + M->initEsc + v7[1]));
        } else {
            if ((v5 & 1) == 0) {
                u8 *v6 = grow_ctx(ptr_of(g32(v4 + 4)), (int)(v5 >> 1));
                s32(v4 + 4, ref_of(v6));
                if (!v6)
                    goto RESET;
            }
            s16(v4 + 2, (u16)(g16(v4 + 2) + (2 * (int)v5 < (int)v14) +
                              2 * (4 * (int)v5 <= (int)v14 && g16(v4 + 2) <= 8 * (int)v5)));
        }
        {
            u32 v8 = ((u32)g16(v4 + 2) + 6U) * 2U * (u32)v11[1];
            u32 v9 = (u32)v15 + (u32)g16(v4 + 2);
            if (v8 >= 6U * v9) {
                u16 add = (u16)((v8 >= 15U * v9) + (v8 >= 12U * v9) +
                                (v8 >= 9U * v9) + 4U);
                s16(v4 + 2, (u16)(g16(v4 + 2) + add));
                v8 = add;
            } else {
                s16(v4 + 2, (u16)(g16(v4 + 2) + 3));
                v8 = (v8 >= 4U * v9) + (v9 < v8) + 1U;
            }
            {
                u8 *v10 = ptr_of(g32(v4 + 4)) + 6 * v5;
                s32(v10 + 2, ref_of(v13));
                v10[0] = v11[0];
                v10[1] = (u8)v8;
                s16(v4, (u16)(v5 + 1));
                v4 = ptr_of(g32(v4 + 8));
            }
        }
    }
    if (!g32(v11 + 2)) {
        s32(M->symstate + 2, ref_of(v13));
        ++M->orderFall;
        goto DONE;
    }
    if (g16(ptr_of(g32(v11 + 2))) || update_model(v16, v12)) {
        M->minctx = ptr_of(g32(M->symstate + 2));
DONE:
        M->maxctx = M->minctx;
        M->ctx3 = v13;
        return 1;
    }
RESET:
    ppm_model_reset();
    M->stamp = 0;
    M->stamp2 = 0xff;
    return 0;
}
static int update_model(int a1, u8 *a2)
{
    u8 *v2 = M->minctx;
    u32 v16 = g32(M->symstate + 2);
    u8 *ptrs[300];
    int nptrs = 0;
    u8 *i;
    u8 *v15;
    int v5, v7;
    u8 *j;
    u32 v8, v9;

    if (a1) {
        if (a1 == 2)
            v2 = ptr_of(g32(M->minctx + 8));
    } else {
        ptrs[nptrs++] = M->symstate;
        if (!g32(M->minctx + 8))
            goto LABEL16;
    }
    if (!a2)
        goto LABEL8;
    i = a2;
    v2 = ptr_of(g32(v2 + 8));
    while (g32(i + 2) == v16) {
        ptrs[nptrs++] = i;
        if (!g32(v2 + 8))
            goto LABEL16;
LABEL8:
        v2 = ptr_of(g32(v2 + 8));
        if (g16(v2) == 1) {
            i = v2 + 2;
        } else {
            i = ptr_of(g32(v2 + 4));
            while (i[0] != M->symstate[0])
                i += 6;
        }
    }
    v2 = ptr_of(g32(i + 2));
LABEL16:
    v15 = ptr_of(v16) + 2;
    if (g16(v2) == 1) {
        v15[1] = v2[3];
    } else {
        v5 = v15[0];
        j = ptr_of(g32(v2 + 4));
        while (v5 != (int)j[0])
            j += 6;
        v7 = j[1] - 1;
        v8 = (u32)g16(v2 + 2) - (u32)g16(v2) - (u32)v7;
        if (v8 < (u32)(2 * v7))
            v9 = (3 * v8 + 2 * (u32)v7 - 1) / (2 * v8);
        else
            v9 = (v8 < 5U * (u32)v7);
        v15[1] = (u8)(v9 + 1);
    }
    while (nptrs > 0) {
        u8 *v10 = v2;
        nptrs--;
        v2 = alloc_end_node();
        if (!v2)
            return 0;
        s32(ptrs[nptrs] + 2, ref_of(v2));
        s16(v2, 1);
        s32(v2 + 8, ref_of(v10));
        memcpy(v2 + 2, v15, 4);
        memcpy(v2 + 6, v15 + 4, 2);
    }
    if (!M->orderFall) {
        s16(ptr_of(v16), 1);
        s32(ptr_of(v16) + 8, ref_of(v2));
    }
    return 1;
}
static void decode_multi(u8 *a1)
{
    u8 *v1;
    int v9, v2;
    M->f4 = g16(a1 + 2);
    v1 = ptr_of(g32(a1 + 4));
    M->range /= M->f4;
    v9 = (int)((M->code - M->low) / M->range);
    v2 = v1[1];
    if (v9 >= v2) {
        M->hiFlag = 0;
        {
            int v4 = (int)g16(a1) - 1;
            for (;;) {
                v1 += 6;
                v2 += v1[1];
                if (v2 > v9)
                    break;
                if (--v4 == 0) {
                    int v5;
                    M->ec = (u32)v2;
                    M->mask[v1[0]] = M->stamp;
                    M->stats = (int)g16(a1);
                    v5 = M->stats - 1;
                    M->symstate = (u8 *)0;
                    do {
                        v1 -= 6;
                        --v5;
                        M->mask[v1[0]] = M->stamp;
                    } while (v5);
                    M->f0 = M->f4;
                    return;
                }
            }
        }
        M->f0 = (u32)v2;
        M->ec = (u32)(v2 - v1[1]);
        M->symstate = v1;
        v1[1] = (u8)(v1[1] + 4);
        s16(a1 + 2, (u16)(g16(a1 + 2) + 4));
        if (v1[1] > v1[-5]) {
            u8 tmp[6];
            memcpy(tmp, v1, 6);
            memcpy(v1, v1 - 6, 6);
            memcpy(v1 - 6, tmp, 6);
            M->symstate = v1 - 6;
            if (v1[-5] > 0x7c)
                recalc_ctx(a1);
        }
    } else {
        M->f0 = (u32)v2;
        M->hiFlag = (u8)(2 * v2 > (int)M->f4);
        M->symstate = v1;
        v1[1] = (u8)(v2 + 4);
        s16(a1 + 2, (u16)(g16(a1 + 2) + 4));
        if (v2 + 4 > 124)
            recalc_ctx(a1);
        M->ec = 0;
    }
}

/* decoder for suffix context */
static void decode_suffix(u8 *a1)
{
    int v19 = (int)g16(a1) - M->stats;
    int v17 = v19;
    u8 *v1;
    u8 *list[256];
    int n = 0;
    u8 *v4;
    int v5 = 0;
    int v8;
    u8 *v9;
    if ((int)g16(a1) == 256) {
        v1 = (M->see + 1376);
        M->f4 = 1;
    } else {
        int v2;
        v1 = M->see + 32 * (u8)M->tab2[v17]
            + 16 * (M->stats > v17)
            + 8 * (g16(a1 + 2) < 11 * (int)g16(a1))
            + 4 * ((ptr_of(g32(a1 + 8)) ? (int)g16(ptr_of(g32(a1 + 8))) - (int)g16(a1) : 0) > v17);
        v2 = (int)g16(v1) >> v1[2];
        s16(v1, (u16)(g16(v1) - v2));
        M->f4 = (u32)(((v2 & 0x3ff) == 0) + (v2 & 0x3ff));
    }
    v4 = ptr_of(g32(a1 + 4)) - 6;
    do {
        do {
            v4 += 6;
        } while (M->mask[v4[0]] == M->stamp);
        list[n++] = v4;
        v5 += v4[1];
        --v19;
    } while (v19);
    M->f4 += (u32)v5;
    M->range /= M->f4;
    v8 = (int)((M->code - M->low) / M->range);
    v9 = list[0];
    if (v5 <= v8) {
        int i;
        M->ec = (u32)v5;
        M->f0 = M->f4;
        for (i = 0; i < n; i++)
            M->mask[list[i][0]] = M->stamp;
        s16(v1, (u16)(g16(v1) + M->f4));
        M->stats = (int)g16(a1);
    } else {
        int v10 = 0;
        int idx = 0;
        for (;;) {
            v10 += v9[1];
            if (v8 < v10)
                break;
            idx++;
            v9 = list[idx];
        }
        M->f0 = (u32)v10;
        M->ec = (u32)(v10 - v9[1]);
        if (v1[2] < 7u) {
            if (--v1[3] == 0) {
                int v12;
                s16(v1, (u16)(g16(v1) * 2));
                v12 = v1[2];
                v1[2] = (u8)(v12 + 1);
                v1[3] = (u8)(3 << v12);
            }
        }
        M->symstate = v9;
        v9[1] = (u8)(v9[1] + 4);
        s16(a1 + 2, (u16)(g16(a1 + 2) + 4));
        if (v9[1] > 0x7c)
            recalc_ctx(a1);
        ++M->stamp;
    }
}
static int ppmd_decode_internal(const u8 *src, u32 slen, u8 *dst, u32 dcap, u32 *dlen)
{
    u32 v4 = 4;
    int v18;
    int v19;
    int v20;
    u32 v17 = 0;
    int i;
    if (slen < 4)
        return 0;
    v18 = (int)g32(src);
    M->maxOrder = (v18 & 0xf) + 1;
    v19 = (u8)(v18 >> 4) + 1;
    v20 = (v18 >> 12) + 65;
    (void)v20;
    if ((v18 >> 12) != 6)
        return 0;
    if (v19 < 1 || v19 > 256)
        return 0;
    if (!ppm_set_mem(v19))
        return 0;
    M->code = 0;
    M->low = 0;
    M->range = 0xffffffffU;
    for (i = 0; i < 4; i++) {
        int v7;
        if (v4 < slen)
            v7 = src[v4++];
        else
            v7 = -1;
        M->code = (M->code << 8) | (u32)v7;
    }
    ppm_model_reset();
    if (M->fail)
        return 0;
    for (;;) {
        if (g16(M->minctx) == 1) {
            u8 *v22 = M->minctx + 2;
            u16 *v9 = (u16 *)((u8*)M->prob + 32 * (int)M->minctx[3] +
                              2 * (int)M->tab3[ptr_of(g32(M->minctx + 8)) ? g16(ptr_of(g32(M->minctx + 8))) : 0] +
                              2 * (int)M->hiFlag);
            M->range = (u32)M->range >> 14;
            if ((M->code - M->low) / M->range >= (u32)g16((u8 *)v9)) {
                M->ec = g16((u8 *)v9);
                {
                    u16 nv = (u16)(g16((u8 *)v9) - ((g16((u8 *)v9) + 32) >> 7));
                    s16((u8 *)v9, nv);
                }
                M->f0 = 0x4000;
                M->initEsc = hkiExpEscape[g16((u8 *)v9) >> 10];
                M->stats = 1;
                M->mask[*v22] = M->stamp;
                M->hiFlag = 0;
                M->symstate = (u8 *)0;
            } else {
                M->symstate = v22;
                v22[1] += (u8)(v22[1] < 0x80);
                M->ec = 0;
                M->f0 = g16((u8 *)v9);
                {
                    u16 nv = (u16)(g16((u8 *)v9) + 128 - ((g16((u8 *)v9) + 32) >> 7));
                    s16((u8 *)v9, nv);
                }
                M->hiFlag = 1;
            }
        } else {
            decode_multi(M->minctx);
        }
        M->low += M->ec * M->range;
        M->range *= M->f0 - M->ec;
    LABEL27:
        if (M->symstate) {
            int v23 = M->symstate[0];
            if (v17 >= dcap)
                return 0;
            dst[v17++] = (u8)v23;
            if (M->orderFall || !g16(ptr_of(g32(M->symstate + 2)))) {
                update_after_symbol();
                if (M->fail)
                    return 0;
                if (!M->stamp) {
                    M->stamp = 1;
                    memset(M->mask, 0, 256);
                }
            } else {
                M->maxctx = ptr_of(g32(M->symstate + 2));
                M->minctx = M->maxctx;
            }
            for (;;) {
                int v13;
                if ((M->low ^ (u32)(M->range + M->low)) >= 0x1000000U) {
                    if (M->range >= 0x8000U)
                        goto LABEL11;
                    M->range = (u32)(0U - M->low) & 0x7fffU;
                }
                if (v4 < slen)
                    v13 = src[v4++];
                else
                    v13 = -1;
                M->code = (M->code << 8) | (u32)v13;
                M->range <<= 8;
                M->low <<= 8;
            }
        }
        for (;;) {
            int v10;
            if ((M->low ^ (u32)(M->range + M->low)) < 0x1000000U)
                goto LABEL17;
            if (M->range >= 0x8000U)
                break;
            M->range = (u32)(0U - M->low) & 0x7fffU;
        LABEL17:
            if (v4 < slen)
                v10 = src[v4++];
            else
                v10 = -1;
            M->code = (M->code << 8) | (u32)v10;
            M->range <<= 8;
            M->low <<= 8;
        }
        for (;;) {
            ++M->orderFall;
            {
                u8 *v12 = ptr_of(g32(M->minctx + 8));
                M->minctx = v12;
                if (!v12)
                    break;
                if (g16(v12) != M->stats) {
                    decode_suffix(v12);
                    M->low += M->ec * M->range;
                    M->range *= M->f0 - M->ec;
                    goto LABEL27;
                }
            }
        }
        *dlen = v17;
        ppm_free_mem();
        return 1;
    LABEL11:
        /* prepare next symbol */
        if (v17 > dcap)
            return 0;
        if (v17 == dcap) {
            /* We cannot know end of stream early; in HKI we know exact
               output size, so when output is full stop. */
            *dlen = v17;
            ppm_free_mem();
            return 1;
        }
        continue;
    }
}
bool HkiPpmdDecode( const unsigned char* src, unsigned long srclen,
                    unsigned char* dst, unsigned long outcap,
                    unsigned long* outlen )
{
    HkiPpmModel model;
    u32 header;
    u32 got = 0;
    int ok;
    if( outlen ) *outlen = 0;
    if( !src || !outlen || srclen < 4 ) return false;
    header = g32(src);
    if( (header >> 12) != 6 ) return false;
    if( ((header & 0xf) + 1) < 1 || ((header & 0xf) + 1) > 16 ) return false;
    if( (((header >> 4) & 0xff) + 1) < 1 || (((header >> 4) & 0xff) + 1) > 256 ) return false;
    if( outcap && !dst ) return false;
    memset(&model, 0, sizeof(model));
    M = &model;
    ok = ppmd_decode_internal(src, (u32)srclen, dst, (u32)outcap, &got);
    if( model.base ) { free(model.base); model.base = 0; }
    M = 0;
    if( !ok ) return false;
    *outlen = got;
    return true;
}
