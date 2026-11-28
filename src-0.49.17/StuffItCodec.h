#ifndef AFX_STUFFITCODEC_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8E1__INCLUDED_
#define AFX_STUFFITCODEC_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8E1__INCLUDED_

// Primitives shared by the clean-room StuffIt providers.  The formats and
// their codecs were studied from the LGPL-3.0 newtua-* sources (themselves
// ports of XADMaster); this is an independent C implementation, not a copy.
// See StuffIt/KI.README.

#include "Tool.h"

// ---- RC4 (StuffIt 5 and StuffItX encrypted forks) ------------------------
struct SitRc4
{
	BYTE s[256];
	BYTE i, j;
};
void SitRc4Init( SitRc4 *rc, const BYTE *key, int keylen );
void SitRc4Apply( SitRc4 *rc, BYTE *buf, int len );

// ---- RLE90 (method 1) -----------------------------------------------------
// b 0x90 n expands b to n copies total; 0x90 0x00 is a literal 0x90.
// Plain rejects n==1; type2 (CP/M Crunch) treats it as another literal 0x90.
bool SitRle90Decode( const BYTE *in, DWORD inlen, DWORD *inpos,
					 BYTE *out, DWORD outlen, bool type2 );

// ---- Prefix codes and bit readers used by methods 5/13 --------------------
#define SIT_CODE_NODES 4096

struct SitCode
{
    int branch[2][SIT_CODE_NODES];
    int n;
};
struct SitLsbBits
{
    const BYTE *data;
    DWORD len;
    DWORD bitpos;
    bool fail;
};

struct SitMsbBits
{
    const BYTE *data;
    DWORD len;
    DWORD bitpos;
    bool fail;
};
int SitCodeNextMsb( SitCode *c, SitMsbBits *b );
int SitMsbBit( SitMsbBits *b );
DWORD SitMsbRead( SitMsbBits *b, int n );
bool Sit5MethodDecode( const BYTE *src, DWORD srclen, BYTE *out, DWORD outlen );

void SitCodeInit( SitCode *c );
bool SitCodeAdd( SitCode *c, DWORD code, int len, int value, bool lowFirst );
bool SitCodeFromLengths( SitCode *c, const unsigned char *lens,
                         int count, int maxlen );
int SitCodeNext( SitCode *c, SitLsbBits *b, bool lowFirst );

int SitLsbBit( SitLsbBits *b );
DWORD SitLsbRead( SitLsbBits *b, int n );

// ---- Unix compress / LZW (method 2, maxbits 14, block mode) --------------
bool SitLzwDecode( const BYTE *in, DWORD inlen, DWORD *inpos,
				   BYTE *out, DWORD outlen, int maxbits );

// ---- StuffIt / PackIt inline-tree Huffman (method 3) ---------------------
// MSB-first serialised tree: bit 1 + 8-bit value = leaf, bit 0 = internal
// (zero subtree then one subtree).  *consumed is the source byte offset
// after decoding, rounded up, which is how the container finds the next
// record.  The tree is bounded so hostile input cannot recurse forever.
bool SitHuffmanDecode( const BYTE *in, DWORD inlen, BYTE *out,
					   DWORD outlen, DWORD *consumed );

// CRC-16/ARC (reflected 0xA001, init 0, no final xor) over a buffer.
WORD SitCrc16( const BYTE *buf, DWORD len );

// StuffIt classic method 15 (Arsenic), implemented in Sit15.cpp.
bool Sit15Decode( const BYTE *src, DWORD srclen, BYTE *out, DWORD outlen );

// StuffIt classic method 13 (LZ+Huffman), implemented in Sit13.cpp.
bool Sit13Decode( const BYTE *src, DWORD srclen, BYTE *out, DWORD outlen );

#endif
