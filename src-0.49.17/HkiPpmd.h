#ifndef AFX_HKIPPMD_H__HKI_PPMD_INCLUDED__
#define AFX_HKIPPMD_H__HKI_PPMD_INCLUDED__

// Decode one HKI PPMd chunk.  The input starts with the 4-byte HKI property
// word 0x6000 | ((mem_mb-1) << 4) | (order-1), followed by the PPMd var. H
// range-coded payload.  Output is bounded by outcap; the actual number of
// bytes produced is stored in *outlen.  Returns false on bad properties or a
// decoding error.
bool HkiPpmdDecode( const unsigned char* src, unsigned long srclen,
                    unsigned char* dst, unsigned long outcap,
                    unsigned long* outlen );

#endif
