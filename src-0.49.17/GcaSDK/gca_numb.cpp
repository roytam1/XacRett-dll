///////////////////////////////////////////////////////////////////
// gca_numb.cpp -- transliteration of RangeCoder::DecodeNumB.
///////////////////////////////////////////////////////////////////
#include "gca_numb.h"

int GcaBitDecoder::decodeNumB(unsigned long* t, int bits, int shift)
{
    unsigned sc = ((unsigned)shift) & 31;
    int result = 0;
    int node = 1;
    int left;
    GcaRangeDecoder* r = rc;
    GcaMemStream* st;
    unsigned long code, range, buf;
    unsigned char* p;
    unsigned char* end;
    if (bits <= 0)
        return 0;
    code = r->code; range = r->range; buf = r->buf;
    st = r->stream;
    p = st->pos;
    end = st->base + st->size;
    left = bits;
    for (;;) {
        unsigned long bound;
        unsigned long pv;
        int bit;
        GCA_RANGE_NORMALIZE_LOCAL(code, range, buf, p, end);
        bound = (range >> 12) * t[node];
        if (code < bound) {
            range = bound;
            pv = t[node];
            t[node] = pv + ((0x1000UL - pv) >> sc);
            bit = 0;
        } else {
            code -= bound;
            range -= bound;
            pv = t[node];
            t[node] = pv - (pv >> sc);
            bit = 1;
        }
        node = bit + node * 2;
        result = bit + result * 2;
        left--;
        if (left == 0)
            break;
    }
    r->code = code; r->range = range; r->buf = buf;
    st->pos = p;
    return result;
}
