///////////////////////////////////////////////////////////////////
// gca_stage.cpp -- decode stages.
///////////////////////////////////////////////////////////////////
#include "gca_stage.h"
#include <string.h>
#include <stdio.h>

void GcaProbTables::clearSpace()
{
    int i;
    for (i = 0; i < 256; i++) t256[i] = 0x800;
    for (i = 0; i < 32; i++) t32[i] = 0x800;
    for (i = 0; i < 65536; i++) t64K[i] = 0x800;
    for (i = 0; i < 8192; i++) t8K[i] = 0x800;
}

void GcaProbTables::clearSpace1()
{
    int i;
    for (i = 0; i < 256; i++) t256[i] = 0x800;
    for (i = 0; i < 32; i++) t32[i] = 0x800;
}

int GcaStages::variableDecode(unsigned char* out, GcaMemStream* stream,
                              unsigned long total, unsigned long mode)
{
    GcaRangeDecoder rc;
    GcaVarDecoder vd;
    GcaBitDecoder bd;
    unsigned char mtf[256];
    int i;
    unsigned long produced = 0;
    unsigned prev = 0;
    /* mode dword fields (verified vs disassembly):
       bit28 = MTF enable, bit24 = run-length enable,
       (>>20)&F = NumB variant (0 plain, 2 V2, else V),
       (>>16)&F = LargeNum variant (0 plain, else _V),
       (>>12)&F = runMAX?, (>>8)&F = LargeNum shift,
       (>>4)&F = V x-param, NumB shift = FULL dword (&31). */
    unsigned useMtf = (mode >> 28) & 1;
    unsigned useRun = (mode >> 24) & 1;
    unsigned vSel = (mode >> 20) & 0xF;
    unsigned lSel = (mode >> 16) & 0xF;
    unsigned f12 = (mode >> 12) & 0xF;
    unsigned lnShift = (mode >> 8) & 0xF;
    unsigned f4  = (mode >> 4) & 0xF;
    rc.setStream(stream);
    rc.decodeInit();
    vd.rc = &rc;
    bd.rc = &rc;
    if (vSel == 0 && lSel == 0)
        pt->clearSpace1();
    else
        pt->clearSpace();
    for (i = 0; i < 256; i++)
        mtf[i] = (unsigned char)i;
    if (total == 0)
        return 1;
    /* Common default GCF2 mode: 8-bit mixed2 tree, no MTF/run stage.
       Keeping the range decoder state local across the whole frame
       avoids a state reload/store for every symbol. */
    if (useRun == 0 && useMtf == 0 && vSel == 2) {
        unsigned long* t1 = pt->t256;
        unsigned long code = rc.code, range = rc.range, buf = rc.buf;
        GcaMemStream* st = rc.stream;
        unsigned char* p = st->pos;
        unsigned char* end = st->base + st->size;
        unsigned sc = ((unsigned)f12) & 31;
        unsigned xc = ((unsigned)f4) & 31;
        while (produced < total) {
            unsigned long* t2 = pt->t64K + ((prev & 0xFF) << 8);
            unsigned long v = 0;
            int node = 1;
            int bi;
            for (bi = 0; bi < 8; bi++) {
                unsigned long mixed, bound;
                unsigned long a, b;
                int bit;
                GCA_RANGE_NORMALIZE_LOCAL(code, range, buf, p, end);
                mixed = (t1[node] + t2[node]) >> 1;
                bound = (range >> 12) * mixed;
                if (code < bound) {
                    range = bound;
                    a = t1[node]; t1[node] = a + ((0x1000UL - a) >> sc);
                    b = t2[node]; t2[node] = b + ((0x1000UL - b) >> xc);
                    bit = 0;
                } else {
                    code -= bound;
                    range -= bound;
                    a = t1[node]; t1[node] = a - (a >> sc);
                    b = t2[node]; t2[node] = b - (b >> xc);
                    bit = 1;
                }
                node = bit + node * 2;
                v = bit + v * 2;
            }
            {
                unsigned sym = (unsigned)v & 0xFF;
                if (produced < total)
                    out[produced++] = (unsigned char)sym;
                prev = sym;
            }
        }
        rc.code = code; rc.range = range; rc.buf = buf;
        st->pos = p;
        return 1;
    }
    for (;;) {
        int idx;
        unsigned sym;
        if (vSel == 0)
            idx = bd.decodeNumB(pt->t256, 8, (int)f12);
        else if (vSel == 2)
            idx = vd.decodeNumB_V2(pt->t256,
                /* (prev&FF)*256 DWORDs: asm scales by 1024 BYTES */
                pt->t64K + ((prev & 0xFF) << 8), 8, (int)f12, (int)f4);
        else
            idx = vd.decodeNumB_V(pt->t256,
                pt->t64K + ((prev & 0xFF) << 8), 8, (int)f12, (int)f4, (int)vSel);
        if (useRun) {
            int len;
            if (lSel)
                len = vd.decodeLargeNum_V(
                    /* (prev&FF)*32 DWORDs: asm scales by 128 BYTES */
                    pt->t8K + ((prev & 0xFF) << 5),
                    pt->t32, 32, (int)lnShift, (int)f4, (int)lSel);
            else
                len = vd.decodeLargeNum(pt->t32, 32, (int)lnShift);
            if (useMtf) {
                unsigned mi = ((unsigned)idx + 1) & 0xFF;
                sym = mtf[mi];
                if (mi) {
                    int k;
                    for (k = (int)mi; k > 0; k--) mtf[k] = mtf[k - 1];
                    mtf[0] = (unsigned char)sym;
                }
            } else {
                sym = (unsigned)idx & 0xFF;
            }
            if (len > 0) {
                unsigned long run = ((unsigned long)len + 1);
                if (run > (total - produced))
                    run = (total - produced);
                memset(out + produced, (int)(sym & 0xFF), (size_t)run);
                produced += run;
            } else {
                if (produced < total) out[produced++] = (unsigned char)sym;
            }
        } else {
            if (useMtf) {
                /* runs off: MTF without the +1 (verified vs asm) */
                unsigned mi = (unsigned)idx & 0xFF;
                sym = mtf[mi];
                if (mi) {
                    int k;
                    for (k = (int)mi; k > 0; k--) mtf[k] = mtf[k - 1];
                    mtf[0] = (unsigned char)sym;
                }
            } else {
                sym = (unsigned)idx & 0xFF;
            }
            if (produced < total) out[produced++] = (unsigned char)sym;
        }
        prev = sym;
        if (produced >= total)
            break;
    }
    return 1;
}

int GcaStages::runLengthDecode(unsigned char* out, GcaMemStream* stream,
                               unsigned long size)
{
    GcaRangeDecoder rc;
    GcaVarDecoder vd;
    GcaBitDecoder bd;
    unsigned char mtf[256];
    int i;
    unsigned long produced = 0;
    rc.setStream(stream);
    rc.decodeInit();
    vd.rc = &rc;
    bd.rc = &rc;
    pt->clearSpace1();
    for (i = 0; i < 256; i++)
        mtf[i] = (unsigned char)i;
    while (produced < size) {
        int idx = bd.decodeNumB(pt->t256, 8, 5);
        int len = vd.decodeLargeNum(pt->t32, 32, 6);
        unsigned mi = ((unsigned)idx + 1) & 0xFF;
        unsigned sym = mtf[mi];
        int k;
        for (k = (int)mi; k > 0; k--) mtf[k] = mtf[k - 1];
        mtf[0] = (unsigned char)sym;
        if (len >= 0) {
            unsigned long run = ((unsigned long)len + 1);
            if (run > (size - produced))
                run = (size - produced);
            memset(out + produced, (int)(sym & 0xFF), (size_t)run);
            produced += run;
        }
    }
    return 1;
}

int GcaStages::iterationDecode(unsigned char* out, const unsigned char* lit,
                               GcaMemStream* stream, int total,
                               unsigned long* hist)
{
    GcaRangeDecoder rc;
    GcaVarDecoder vd;
    unsigned long locA[32], locB[32];
    int i;
    int outPos = 0;
    int litPos = 0;
    unsigned rolling = 0;
    rc.setStream(stream);
    rc.decodeInit();
    vd.rc = &rc;
    for (i = 0; i < 32; i++) locA[i] = locB[i] = 0x800;
    if (total <= 0)
        return 1;
    while (outPos < total) {
        /* literal phase: count from local table A */
        int v = vd.decodeLargeNum(locA, 32, 6);
        int k;
        if (v < 0)
            return 0;
        {
            int count = v;
            if (count > total - outPos)
                count = total - outPos;
            for (k = 0; k < count; k++) {
                unsigned char b = lit[litPos++];
                out[outPos] = b;
                hist[(rolling & 0xFFFF)] = (unsigned long)outPos;
                rolling = ((rolling & 0xFF) << 8) | b;
                outPos++;
            }
        }
        if (outPos >= total)
            break;
        /* match phase: the length is coded as (length - 64) and is used
           unconditionally.  A coded 0 therefore means a 64 byte match,
           not "no match": gcac.exe's own decoder (sub_4101B0) adds the
           64 without testing the value. */
        {
            int m = vd.decodeLargeNum(locB, 32, 6);
            int mlen;
            unsigned h = rolling & 0xFFFF;
            int src;
            int j;
            if (m < 0)
                return 0;
            mlen = m + 0x40;
            src = (int)hist[h];
            if (src < 0 || src > outPos)
                return 0; /* original throws */
            for (j = 0; j < mlen && outPos < total; j++) {
                unsigned char b = out[src++];
                out[outPos] = b;
                hist[(rolling & 0xFFFF)] = (unsigned long)outPos;
                rolling = ((rolling & 0xFF) << 8) | b;
                outPos++;
            }
        }
    }
    return 1;
}
