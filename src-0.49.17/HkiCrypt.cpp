// FlexCompress / WinHKI encryption primitives.
//
// Standard public algorithms plus the documented FlexCompress variations:
//   - Rijndael-256 key schedule (implemented in wzaes/wzaes.c)
//   - 3TDES is a 24-byte parallel DES construction with the swap-coordinate bug
//   - Twofish key schedule uses A + (B >> 1) instead of A + 2*B
//   - Cipher feedback mode starts each verifier/chunk at S = FF..FF and is
//     not standard CBC; partial final blocks use E(S) as an XOR stream.
// RipeMD-128/256 are written from the published RIPEMD-128/256 definitions.

#include "stdafx.h"
#include "HkiCrypt.h"
#include "HkiCryptTables.h"
#include "wzaes/wzaes.h"

#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

extern "C" {
struct HkiBfCtx { unsigned P[18]; unsigned S[4][256]; };
void Blowfish_Init( HkiBfCtx* Ctx, unsigned char* Key, int KeyLen );
void Blowfish_Encrypt( HkiBfCtx* Ctx, unsigned int* xl, unsigned int* xr );
void Blowfish_Decrypt( HkiBfCtx* Ctx, unsigned int* xl, unsigned int* xr );
}

static u32 hkiRd32( const u8* p )
{
	return (u32)p[0] | ((u32)p[1] << 8) |
	       ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void hkiWr32( u8* p, u32 v )
{
	p[0] = (u8)v;
	p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16);
	p[3] = (u8)(v >> 24);
}

static u32 hkiRol32( u32 x, int n )
{
	return (u32)((x << n) | (x >> (32 - n)));
}

/* ------------------------------------------------------------------ */
/* RIPEMD-128 / RIPEMD-256                                            */
/* ------------------------------------------------------------------ */

static u32 rmdF( int round, u32 x, u32 y, u32 z )
{
	switch( round )
	{
	case 0: return x ^ y ^ z;
	case 1: return (x & y) | (~x & z);
	case 2: return (x | ~y) ^ z;
	default: return (x & z) | (y & ~z);
	}
}

static const unsigned char rmdRL[64] = {
	 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,
	 7, 4,13, 1,10, 6,15, 3,12, 0, 9, 5, 2,14,11, 8,
	 3,10,14, 4, 9,15, 8, 1, 2, 7, 0, 6,13,11, 5,12,
	 1, 9,11,10, 0, 8,12, 4,13, 3, 7,15,14, 5, 6, 2
};
static const unsigned char rmdRR[64] = {
	 5,14, 7, 0, 9, 2,11, 4,13, 6,15, 8, 1,10, 3,12,
	 6,11, 3, 7, 0,13, 5,10,14,15, 8,12, 4, 9, 1, 2,
	15, 5, 1, 3, 7,14, 6, 9,11, 8,12, 2,10, 0, 4,13,
	 8, 6, 4, 1, 3,11,15, 0, 5,12, 2,13, 9, 7,10,14
};
static const unsigned char rmdSL[64] = {
	11,14,15,12, 5, 8, 7, 9,11,13,14,15, 6, 7, 9, 8,
	 7, 6, 8,13,11, 9, 7,15, 7,12,15, 9,11, 7,13,12,
	11,13, 6, 7,14, 9,13,15,14, 8,13, 6, 5,12, 7, 5,
	11,12,14,15,14,15, 9, 8, 9,14, 5, 6, 8, 6, 5,12
};
static const unsigned char rmdSR[64] = {
	 8, 9, 9,11,13,15,15, 5, 7, 7, 8,11,14,14,12, 6,
	 9,13,15, 7,12, 8, 9,11, 7, 7,12, 7, 6,15,13,11,
	 9, 7,15,11, 8, 6, 6,14,12,13, 5,14,13,13, 7, 5,
	15, 5, 8,11,14,14, 6,14, 6, 9,12, 9,12, 5,15, 8
};
static const u32 rmdKL[4] = {
	0x00000000UL, 0x5a827999UL, 0x6ed9eba1UL, 0x8f1bbcdcUL
};
static const u32 rmdKR[4] = {
	0x50a28be6UL, 0x5c4dd124UL, 0x6d703ef3UL, 0x00000000UL
};

static void rmd128Block( u32 h[4], const u8* p )
{
	u32 x[16], al, bl, cl, dl, ar, br, cr, dr, t;
	u32 h0 = h[0], h1 = h[1], h2 = h[2], h3 = h[3];
	int i;
	for( i = 0; i < 16; i++ ) x[i] = hkiRd32(p + 4 * i);
	al = ar = h0; bl = br = h1; cl = cr = h2; dl = dr = h3;
	for( i = 0; i < 64; i++ )
	{
		int r = i >> 4;
		t = hkiRol32(al + rmdF(r, bl, cl, dl) + x[rmdRL[i]] + rmdKL[r], rmdSL[i]);
		al = dl; dl = cl; cl = bl; bl = t;
		t = hkiRol32(ar + rmdF(3 - r, br, cr, dr) + x[rmdRR[i]] + rmdKR[r], rmdSR[i]);
		ar = dr; dr = cr; cr = br; br = t;
	}
	h[0] = h1 + cl + dr;
	h[1] = h2 + dl + ar;
	h[2] = h3 + al + br;
	h[3] = h0 + bl + cr;
}

static void rmd256Block( u32 h[8], const u8* p )
{
	u32 x[16], al, bl, cl, dl, ar, br, cr, dr, t;
	int i;
	for( i = 0; i < 16; i++ ) x[i] = hkiRd32(p + 4 * i);
	al = h[0]; bl = h[1]; cl = h[2]; dl = h[3];
	ar = h[4]; br = h[5]; cr = h[6]; dr = h[7];
	for( i = 0; i < 64; i++ )
	{
		int r = i >> 4;
		t = hkiRol32(al + rmdF(r, bl, cl, dl) + x[rmdRL[i]] + rmdKL[r], rmdSL[i]);
		al = dl; dl = cl; cl = bl; bl = t;
		t = hkiRol32(ar + rmdF(3 - r, br, cr, dr) + x[rmdRR[i]] + rmdKR[r], rmdSR[i]);
		ar = dr; dr = cr; cr = br; br = t;
		if( i == 15 ) { t = al; al = ar; ar = t; }
		else if( i == 31 ) { t = bl; bl = br; br = t; }
		else if( i == 47 ) { t = cl; cl = cr; cr = t; }
		else if( i == 63 ) { t = dl; dl = dr; dr = t; }
	}
	h[0] += al; h[1] += bl; h[2] += cl; h[3] += dl;
	h[4] += ar; h[5] += br; h[6] += cr; h[7] += dr;
}

static void rmdDigest( u32* h, int words, const u8* data, u32 len, u8* out,
                       void (*block)(u32*, const u8*) )
{
	u8 buf[64];
	u32 off = 0, rem, bits_lo, bits_hi, i;
	while( len >= 64 )
	{
		block(h, data + off);
		off += 64;
		len -= 64;
	}
	rem = len;
	memset(buf, 0, sizeof(buf));
	if( rem ) memcpy(buf, data + off, rem);
	buf[rem] = 0x80;
	if( rem >= 56 )
	{
		block(h, buf);
		memset(buf, 0, sizeof(buf));
	}
	bits_lo = (off + rem) << 3;
	bits_hi = (off + rem) >> 29;
	hkiWr32(buf + 56, bits_lo);
	hkiWr32(buf + 60, bits_hi);
	block(h, buf);
	for( i = 0; i < (u32)words; i++ ) hkiWr32(out + 4 * i, h[i]);
}

static void hkiRipeMd128( const u8* data, u32 len, u8 out[16] )
{
	u32 h[4] = { 0x67452301UL, 0xefcdab89UL, 0x98badcfeUL, 0x10325476UL };
	if( !data && len ) return;
	rmdDigest(h, 4, data ? data : (const u8*)"", len, out, rmd128Block);
}

static void hkiRipeMd256( const u8* data, u32 len, u8 out[32] )
{
	u32 h[8] = {
		0x67452301UL, 0xefcdab89UL, 0x98badcfeUL, 0x10325476UL,
		0x76543210UL, 0xfedcba98UL, 0x89abcdefUL, 0x01234567UL
	};
	if( !data && len ) return;
	rmdDigest(h, 8, data ? data : (const u8*)"", len, out, rmd256Block);
}

/* ------------------------------------------------------------------ */
/* AES wrappers (shared wzaes block core)                             */
/* ------------------------------------------------------------------ */

typedef struct {
	iz_aesblk ctx;
} hkiAesCtx;

static int hkiAesSetKey( hkiAesCtx* c, const u8* key, u32 keylen )
{
	if( keylen == 16 ) return iz_aesblk_init(&c->ctx, key, 16);
	if( keylen == 32 ) return iz_aesblk_init_hki256(&c->ctx, key);
	return 0;
}

static void hkiAesEnc( const hkiAesCtx* c, const u8 in[16], u8 out[16] )
{
	iz_aesblk_encrypt(&c->ctx, in, out);
}

static void hkiAesDec( const hkiAesCtx* c, const u8 in[16], u8 out[16] )
{
	iz_aesblk_decrypt(&c->ctx, in, out);
}

/* ------------------------------------------------------------------ */
/* Blowfish adapter over unsqx/crypt/bf/bf_crypt.c                    */
/* ------------------------------------------------------------------ */

typedef struct {
	HkiBfCtx ctx;
} hkiBfCtx;

static int hkiBfSetKey( hkiBfCtx* c, const u8* key, u32 keylen )
{
	if( keylen == 0 ) return 0;
	Blowfish_Init(&c->ctx, (unsigned char*)key, (int)keylen);
	return 1;
}

static void hkiBfEnc( const hkiBfCtx* c, const u8 in[8], u8 out[8] )
{
	unsigned int l, r;
	l = ((u32)in[0] << 24) | ((u32)in[1] << 16) | ((u32)in[2] << 8) | in[3];
	r = ((u32)in[4] << 24) | ((u32)in[5] << 16) | ((u32)in[6] << 8) | in[7];
	Blowfish_Encrypt((HkiBfCtx*)&c->ctx, &l, &r);
	out[0] = (u8)(l >> 24); out[1] = (u8)(l >> 16);
	out[2] = (u8)(l >> 8);  out[3] = (u8)l;
	out[4] = (u8)(r >> 24); out[5] = (u8)(r >> 16);
	out[6] = (u8)(r >> 8);  out[7] = (u8)r;
}

static void hkiBfDec( const hkiBfCtx* c, const u8 in[8], u8 out[8] )
{
	unsigned int l, r;
	l = ((u32)in[0] << 24) | ((u32)in[1] << 16) | ((u32)in[2] << 8) | in[3];
	r = ((u32)in[4] << 24) | ((u32)in[5] << 16) | ((u32)in[6] << 8) | in[7];
	Blowfish_Decrypt((HkiBfCtx*)&c->ctx, &l, &r);
	out[0] = (u8)(l >> 24); out[1] = (u8)(l >> 16);
	out[2] = (u8)(l >> 8);  out[3] = (u8)l;
	out[4] = (u8)(r >> 24); out[5] = (u8)(r >> 16);
	out[6] = (u8)(r >> 8);  out[7] = (u8)r;
}

/* ------------------------------------------------------------------ */
/* DES / HKI 3TDES                                                    */
/* ------------------------------------------------------------------ */

typedef struct {
	u8 sub[16][8];
} hkiDesCtx;

typedef struct {
	hkiDesCtx k[3];
} hki3DesCtx;

static u32 des_sp[8][64];
static int des_sp_ready = 0;

static void desInitSp( void )
{
	int sb, v;
	if( des_sp_ready ) return;
	for( sb = 0; sb < 8; sb++ )
	{
		for( v = 0; v < 64; v++ )
		{
			int row = ((v & 0x20) >> 4) | (v & 1);
			int col = (v >> 1) & 15;
			int sv = hki_des_sbox[sb * 64 + row * 16 + col];
			u32 out = 0;
			int i;
			for( i = 0; i < 32; i++ )
			{
				int src = hki_des_p[i] - 1;
				int bit;
				if( src >= 4 * sb && src < 4 * sb + 4 )
					bit = (sv >> (3 - (src - 4 * sb))) & 1;
				else
					bit = 0;
				out = (out << 1) | (u32)bit;
			}
			des_sp[sb][v] = out;
		}
	}
	des_sp_ready = 1;
}

static int desGetBit64( const u8 in[8], int pos )
{
	int idx = pos - 1;
	return (in[idx >> 3] >> (7 - (idx & 7))) & 1;
}

static int desGetBitHalf( u32 x, int pos )
{
	return (int)((x >> (32 - pos)) & 1U);
}

static u32 desF( const hkiDesCtx* ctx, u32 r, int round, int decrypt )
{
	u32 out = 0;
	int sb, k;
	for( sb = 0; sb < 8; sb++ )
	{
		int v = 0;
		for( k = 0; k < 6; k++ )
			v = (v << 1) | desGetBitHalf(r, hki_des_e[sb * 6 + k]);
		v ^= decrypt ? ctx->sub[15 - round][sb] : ctx->sub[round][sb];
		out ^= des_sp[sb][v & 63];
	}
	return out;
}

static void desBlock( const hkiDesCtx* ctx, const u8 in[8], u8 out[8], int decrypt )
{
	u32 l = 0, r = 0, t;
	u32 fl, fr;
	int i, round;
	for( i = 0; i < 32; i++ )
		l = (l << 1) | (u32)desGetBit64(in, hki_des_ip[i]);
	for( i = 32; i < 64; i++ )
		r = (r << 1) | (u32)desGetBit64(in, hki_des_ip[i]);
	for( round = 0; round < 16; round++ )
	{
		t = l ^ desF(ctx, r, round, decrypt);
		l = r;
		r = t;
	}
	fl = r;
	fr = l;
	memset(out, 0, 8);
	for( i = 0; i < 64; i++ )
	{
		int pos = hki_des_fp[i] - 1;
		int bit = (pos < 32) ? desGetBitHalf(fl, pos + 1)
		                     : desGetBitHalf(fr, pos - 32 + 1);
		if( i & 7 )
			out[i >> 3] = (u8)((out[i >> 3] << 1) | (u8)bit);
		else
			out[i >> 3] = (u8)bit;
	}
}

static int hkiDesSetKey( hkiDesCtx* ctx, const u8* key, u32 keylen )
{
	u8 k[8], cd[56], tmp[56];
	int i, round;
	desInitSp();
	memset(k, 0, sizeof(k));
	if( keylen > 8 ) keylen = 8;
	memcpy(k, key, keylen);
	for( i = 0; i < 56; i++ )
		cd[i] = (u8)desGetBit64(k, hki_des_pc1[i]);
	for( round = 0; round < 16; round++ )
	{
		int sh = hki_des_shifts[round];
		memset(ctx->sub[round], 0, 8);
		for( i = 0; i < 28; i++ )
			tmp[i] = cd[(i + sh) % 28];
		for( i = 0; i < 28; i++ )
			tmp[28 + i] = cd[28 + ((i + sh) % 28)];
		memcpy(cd, tmp, 56);
		for( i = 0; i < 48; i += 6 )
		{
			int j;
			for( j = 0; j < 6; j++ )
				ctx->sub[round][i / 6] = (u8)((ctx->sub[round][i / 6] << 1) |
				                          cd[hki_des_pc2[i + j] - 1]);
		}
	}
	return 1;
}

static int hki3DesSetKey( hki3DesCtx* ctx, const u8* key, u32 keylen )
{
	u8 k[24];
	memset(k, 0, sizeof(k));
	if( keylen > 24 ) keylen = 24;
	memcpy(k, key, keylen);
	hkiDesSetKey(&ctx->k[0], k, 8);
	hkiDesSetKey(&ctx->k[1], k + 8, 8);
	hkiDesSetKey(&ctx->k[2], k + 16, 8);
	return 1;
}

static void swapMid24( u8 b[24] )
{
	int i;
	for( i = 0; i < 4; i++ )
	{
		u8 t = b[4 + i];
		b[4 + i] = b[8 + i];
		b[8 + i] = t;
	}
}

static void des24Chunks( const hkiDesCtx* ctx, u8 b[24], int decrypt )
{
	u8 t[8];
	int i;
	for( i = 0; i < 3; i++ )
	{
		desBlock(ctx, b + 8 * i, t, decrypt);
		memcpy(b + 8 * i, t, 8);
	}
}

static void hki3DesEnc( const hki3DesCtx* ctx, const u8 in[24], u8 out[24] )
{
	u8 b[24];
	memcpy(b, in, 24);
	des24Chunks(&ctx->k[0], b, 0);
	swapMid24(b);
	des24Chunks(&ctx->k[1], b, 1);
	swapMid24(b);
	des24Chunks(&ctx->k[2], b, 0);
	memcpy(out, b, 24);
}

static void hki3DesDec( const hki3DesCtx* ctx, const u8 in[24], u8 out[24] )
{
	u8 b[24];
	memcpy(b, in, 24);
	des24Chunks(&ctx->k[2], b, 1);
	swapMid24(b);
	des24Chunks(&ctx->k[1], b, 0);
	swapMid24(b);
	des24Chunks(&ctx->k[0], b, 1);
	memcpy(out, b, 24);
}

/* ------------------------------------------------------------------ */
/* Twofish (FlexCompress key schedule variation)                      */
/* ------------------------------------------------------------------ */

typedef struct {
	u32 k[40];
	u32 s[4];
	int kw;
} hkiTfCtx;

static u32 tf_mt[4][256];
static int tf_mt_ready = 0;

static u8 tfGmulPoly( u8 a, u8 b, u16 poly )
{
	u16 aa = (u16)a;
	u8 r = 0;
	int i;
	for( i = 0; i < 8; i++ )
	{
		if( b & 1 ) r ^= (u8)aa;
		b >>= 1;
		aa <<= 1;
		if( aa & 0x100 ) aa ^= poly;
	}
	return r;
}

static u8 tfGmul( u8 a, u8 b ) { return tfGmulPoly(a, b, 0x169); }
static u8 tfGmulRs( u8 a, u8 b ) { return tfGmulPoly(a, b, 0x14d); }

static void tfInitMt( void )
{
	int x;
	static const u8 col0[4] = { 0x01, 0x5b, 0xef, 0xef };
	static const u8 col1[4] = { 0xef, 0xef, 0x5b, 0x01 };
	static const u8 col2[4] = { 0x5b, 0xef, 0x01, 0xef };
	static const u8 col3[4] = { 0x5b, 0x01, 0xef, 0x5b };
	if( tf_mt_ready ) return;
	for( x = 0; x < 256; x++ )
	{
		u8 v0 = hki_tf_q1[x];
		u8 v1 = hki_tf_q0[x];
		u8 v2 = hki_tf_q1[x];
		u8 v3 = hki_tf_q0[x];
		u32 w0 = 0, w1 = 0, w2 = 0, w3 = 0;
		int r;
		for( r = 0; r < 4; r++ )
		{
			w0 |= (u32)tfGmul(col0[r], v0) << (8 * r);
			w1 |= (u32)tfGmul(col1[r], v1) << (8 * r);
			w2 |= (u32)tfGmul(col2[r], v2) << (8 * r);
			w3 |= (u32)tfGmul(col3[r], v3) << (8 * r);
		}
		tf_mt[0][x] = w0; tf_mt[1][x] = w1;
		tf_mt[2][x] = w2; tf_mt[3][x] = w3;
	}
	tf_mt_ready = 1;
}

static u32 tfHfunc( u32 x, const u32* L, int kw )
{
	u8 b0 = (u8)x;
	u8 b1 = (u8)(x >> 8);
	u8 b2 = (u8)(x >> 16);
	u8 b3 = (u8)(x >> 24);
	u32 w;
	if( kw == 4 )
	{
		w = L[3];
		b0 = (u8)(hki_tf_q1[b0] ^ (u8)w);
		b1 = (u8)(hki_tf_q0[b1] ^ (u8)(w >> 8));
		b2 = (u8)(hki_tf_q0[b2] ^ (u8)(w >> 16));
		b3 = (u8)(hki_tf_q1[b3] ^ (u8)(w >> 24));
	}
	if( kw >= 3 )
	{
		w = L[2];
		b0 = (u8)(hki_tf_q1[b0] ^ (u8)w);
		b1 = (u8)(hki_tf_q1[b1] ^ (u8)(w >> 8));
		b2 = (u8)(hki_tf_q0[b2] ^ (u8)(w >> 16));
		b3 = (u8)(hki_tf_q0[b3] ^ (u8)(w >> 24));
	}
	w = L[1];
	b0 = (u8)(hki_tf_q0[b0] ^ (u8)w);
	b1 = (u8)(hki_tf_q1[b1] ^ (u8)(w >> 8));
	b2 = (u8)(hki_tf_q0[b2] ^ (u8)(w >> 16));
	b3 = (u8)(hki_tf_q1[b3] ^ (u8)(w >> 24));
	w = L[0];
	b0 = (u8)(hki_tf_q0[b0] ^ (u8)w);
	b1 = (u8)(hki_tf_q0[b1] ^ (u8)(w >> 8));
	b2 = (u8)(hki_tf_q1[b2] ^ (u8)(w >> 16));
	b3 = (u8)(hki_tf_q1[b3] ^ (u8)(w >> 24));
	return tf_mt[0][b0] ^ tf_mt[1][b1] ^ tf_mt[2][b2] ^ tf_mt[3][b3];
}

static u32 tfG0( const hkiTfCtx* ctx, u32 x ) { return tfHfunc(x, ctx->s, ctx->kw); }
static u32 tfG1( const hkiTfCtx* ctx, u32 x ) { return tfHfunc(hkiRol32(x, 8), ctx->s, ctx->kw); }

static u32 tfRs( const u8 key8[8] )
{
	static const u8 rs[4][8] = {
		{ 0x01, 0xa4, 0x55, 0x87, 0x5a, 0x58, 0xdb, 0x9e },
		{ 0xa4, 0x56, 0x82, 0xf3, 0x1e, 0xc6, 0x68, 0xe5 },
		{ 0x02, 0xa1, 0xfc, 0xc1, 0x47, 0xae, 0x3d, 0x19 },
		{ 0xa4, 0x55, 0x87, 0x5a, 0x58, 0xdb, 0x9e, 0x03 }
	};
	u32 out = 0;
	int r, c;
	for( r = 0; r < 4; r++ )
	{
		u8 v = 0;
		for( c = 0; c < 8; c++ )
			v ^= tfGmulRs(rs[r][c], key8[c]);
		out |= (u32)v << (8 * r);
	}
	return out;
}

static int hkiTfSetKey( hkiTfCtx* ctx, const u8* key, u32 keylen )
{
	u8 kb[32];
	u32 M[8], me[4], mo[4], rho2;
	int kw, i;
	tfInitMt();
	memset(kb, 0, sizeof(kb));
	if( keylen > 32 ) keylen = 32;
	memcpy(kb, key, keylen);
	if( keylen <= 16 ) kw = 2;
	else if( keylen <= 24 ) kw = 3;
	else kw = 4;
	ctx->kw = kw;
	memset(M, 0, sizeof(M));
	for( i = 0; i < 2 * kw; i++ ) M[i] = hkiRd32(kb + 4 * i);
	memset(me, 0, sizeof(me));
	memset(mo, 0, sizeof(mo));
	memset(ctx->s, 0, sizeof(ctx->s));
	for( i = 0; i < kw; i++ )
	{
		me[i] = M[2 * i];
		mo[i] = M[2 * i + 1];
		ctx->s[kw - 1 - i] = tfRs(kb + 8 * i);
	}
	rho2 = 0x01010101UL;
	for( i = 0; i < 20; i++ )
	{
		u32 idx_a = (u32)(2 * i) * rho2;
		u32 idx_b = (u32)(2 * i + 1) * rho2;
		u32 a = tfHfunc(idx_a, me, kw);
		u32 b = hkiRol32(tfHfunc(idx_b, mo, kw), 8);
		ctx->k[2 * i] = a + b;
		ctx->k[2 * i + 1] = hkiRol32(a + (b >> 1), 9);
	}
	return 1;
}

static void hkiTfEnc( const hkiTfCtx* ctx, const u8 in[16], u8 out[16] )
{
	u32 x0, x1, x2, x3;
	int r;
	x0 = hkiRd32(in + 0) ^ ctx->k[0];
	x1 = hkiRd32(in + 4) ^ ctx->k[1];
	x2 = hkiRd32(in + 8) ^ ctx->k[2];
	x3 = hkiRd32(in + 12) ^ ctx->k[3];
	for( r = 0; r < 8; r++ )
	{
		int kb = 8 + 4 * r;
		u32 t0 = tfG0(ctx, x0);
		u32 t1 = tfG1(ctx, x1);
		x3 = hkiRol32(x3, 1) ^ (t0 + 2 * t1 + ctx->k[kb + 1]);
		x2 = hkiRol32(x2 ^ (t0 + t1 + ctx->k[kb]), 31);
		t0 = tfG0(ctx, x2);
		t1 = tfG1(ctx, x3);
		x1 = hkiRol32(x1, 1) ^ (t0 + 2 * t1 + ctx->k[kb + 3]);
		x0 = hkiRol32(x0 ^ (t0 + t1 + ctx->k[kb + 2]), 31);
	}
	hkiWr32(out + 0, x2 ^ ctx->k[4]);
	hkiWr32(out + 4, x3 ^ ctx->k[5]);
	hkiWr32(out + 8, x0 ^ ctx->k[6]);
	hkiWr32(out + 12, x1 ^ ctx->k[7]);
}

static void hkiTfDec( const hkiTfCtx* ctx, const u8 in[16], u8 out[16] )
{
	u32 x0, x1, x2, x3;
	int r;
	x2 = hkiRd32(in + 0) ^ ctx->k[4];
	x3 = hkiRd32(in + 4) ^ ctx->k[5];
	x0 = hkiRd32(in + 8) ^ ctx->k[6];
	x1 = hkiRd32(in + 12) ^ ctx->k[7];
	for( r = 7; r >= 0; r-- )
	{
		int kb = 8 + 4 * r;
		u32 t0 = tfG0(ctx, x2);
		u32 t1 = tfG1(ctx, x3);
		u32 f2 = t0 + t1 + ctx->k[kb + 2];
		u32 f3 = t0 + 2 * t1 + ctx->k[kb + 3];
		x0 = hkiRol32(x0, 1) ^ f2;
		x1 = hkiRol32(x1 ^ f3, 31);
		t0 = tfG0(ctx, x0);
		t1 = tfG1(ctx, x1);
		f2 = t0 + t1 + ctx->k[kb];
		f3 = t0 + 2 * t1 + ctx->k[kb + 1];
		x2 = hkiRol32(x2, 1) ^ f2;
		x3 = hkiRol32(x3 ^ f3, 31);
	}
	hkiWr32(out + 0, x0 ^ ctx->k[0]);
	hkiWr32(out + 4, x1 ^ ctx->k[1]);
	hkiWr32(out + 8, x2 ^ ctx->k[2]);
	hkiWr32(out + 12, x3 ^ ctx->k[3]);
}

/* ------------------------------------------------------------------ */
/* Square                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
	u32 enc[9][4];
	u32 dec[9][4];
} hkiSqCtx;

static u32 sq_et[4][256];
static u32 sq_dt[4][256];
static u32 sq_keytab[256];
static int sq_ready = 0;

static u8 sqGmul( u8 a, u8 b )
{
	u16 aa = (u16)a;
	u8 r = 0;
	int i;
	for( i = 0; i < 8; i++ )
	{
		if( b & 1 ) r ^= (u8)aa;
		b >>= 1;
		aa <<= 1;
		if( aa & 0x100 ) aa ^= 0x1f5;
	}
	return r;
}

static void sqInit( void )
{
	static const u8 ce[4][4] = {
		{ 2, 1, 1, 3 }, { 3, 2, 1, 1 }, { 1, 3, 2, 1 }, { 1, 1, 3, 2 }
	};
	static const u8 cd[4][4] = {
		{ 14, 9, 13, 11 }, { 11, 14, 9, 13 },
		{ 13, 11, 14, 9 }, { 9, 13, 11, 14 }
	};
	int x, i, r;
	if( sq_ready ) return;
	for( x = 0; x < 256; x++ )
	{
		u32 kt[4], kw = 0;
		kt[0] = sqGmul(2, (u8)x);
		kt[1] = x;
		kt[2] = x;
		kt[3] = sqGmul(3, (u8)x);
		for( r = 0; r < 4; r++ ) kw |= kt[r] << (8 * r);
		sq_keytab[x] = kw;
		for( i = 0; i < 4; i++ )
		{
			u32 we = 0, wd = 0;
			for( r = 0; r < 4; r++ )
			{
				we |= (u32)sqGmul(ce[i][r], hki_sq_s[x]) << (8 * r);
				wd |= (u32)sqGmul(cd[i][r], hki_sq_is[x]) << (8 * r);
			}
			sq_et[i][x] = we;
			sq_dt[i][x] = wd;
		}
	}
	sq_ready = 1;
}

static u32 sqLword( u32 w )
{
	u32 a = sq_keytab[w & 0xff];
	u32 b = sq_keytab[(w >> 8) & 0xff];
	u32 c = sq_keytab[(w >> 16) & 0xff];
	u32 d = sq_keytab[(w >> 24) & 0xff];
	return a ^ ((b << 8) | (b >> 24)) ^
	       ((c << 16) | (c >> 16)) ^ ((d << 24) | (d >> 8));
}

static int hkiSqSetKey( hkiSqCtx* ctx, const u8* key, u32 keylen )
{
	u8 k[16];
	u32 raw[9][4];
	int i, j;
	sqInit();
	memset(k, 0, sizeof(k));
	if( keylen > 16 ) keylen = 16;
	memcpy(k, key, keylen);
	for( i = 0; i < 4; i++ ) raw[0][i] = hkiRd32(k + 4 * i);
	for( i = 1; i < 9; i++ )
	{
		u32 prev3 = raw[i - 1][3];
		u32 r3 = (prev3 >> 8) | (prev3 << 24);
		raw[i][0] = (u32)((1UL << (i - 1)) ^ raw[i - 1][0] ^ r3);
		raw[i][1] = raw[i][0] ^ raw[i - 1][1];
		raw[i][2] = raw[i][1] ^ raw[i - 1][2];
		raw[i][3] = raw[i][2] ^ raw[i - 1][3];
	}
	for( i = 0; i < 8; i++ )
		for( j = 0; j < 4; j++ )
			ctx->enc[i][j] = sqLword(raw[i][j]);
	for( j = 0; j < 4; j++ ) ctx->enc[8][j] = raw[8][j];
	for( j = 0; j < 4; j++ ) ctx->dec[0][j] = raw[8][j];
	for( i = 1; i <= 7; i++ )
		for( j = 0; j < 4; j++ )
			ctx->dec[i][j] = raw[8 - i][j];
	for( j = 0; j < 4; j++ ) ctx->dec[8][j] = ctx->enc[0][j];
	return 1;
}

static void hkiSqEnc( const hkiSqCtx* ctx, const u8 in[16], u8 out[16] )
{
	u32 w[4], nw[4], t[4];
	int i, b, r;
	for( i = 0; i < 4; i++ ) w[i] = hkiRd32(in + 4 * i) ^ ctx->enc[0][i];
	for( r = 1; r < 8; r++ )
	{
		for( b = 0; b < 4; b++ )
		{
			u32 v = 0;
			for( i = 0; i < 4; i++ )
				v ^= sq_et[i][(w[i] >> (8 * b)) & 0xff];
			nw[b] = v ^ ctx->enc[r][b];
		}
		for( i = 0; i < 4; i++ ) w[i] = nw[i];
	}
	for( b = 0; b < 4; b++ )
	{
		u32 v = 0;
		for( i = 0; i < 4; i++ )
			v |= (u32)hki_sq_s[(w[i] >> (8 * b)) & 0xff] << (8 * i);
		t[b] = v ^ ctx->enc[8][b];
	}
	for( i = 0; i < 4; i++ ) hkiWr32(out + 4 * i, t[i]);
}

static void hkiSqDec( const hkiSqCtx* ctx, const u8 in[16], u8 out[16] )
{
	u32 w[4], nw[4], t[4];
	int i, b, r;
	for( i = 0; i < 4; i++ ) w[i] = hkiRd32(in + 4 * i) ^ ctx->dec[0][i];
	for( r = 1; r < 8; r++ )
	{
		for( b = 0; b < 4; b++ )
		{
			u32 v = 0;
			for( i = 0; i < 4; i++ )
				v ^= sq_dt[i][(w[i] >> (8 * b)) & 0xff];
			nw[b] = v ^ ctx->dec[r][b];
		}
		for( i = 0; i < 4; i++ ) w[i] = nw[i];
	}
	for( b = 0; b < 4; b++ )
	{
		u32 v = 0;
		for( i = 0; i < 4; i++ )
			v |= (u32)hki_sq_is[(w[i] >> (8 * b)) & 0xff] << (8 * i);
		t[b] = v ^ ctx->dec[8][b];
	}
	for( i = 0; i < 4; i++ ) hkiWr32(out + 4 * i, t[i]);
}

/* ------------------------------------------------------------------ */
/* FlexCompress cipher framework                                      */
/* ------------------------------------------------------------------ */

typedef union {
	hkiAesCtx aes;
	hkiDesCtx des;
	hki3DesCtx des3;
	hkiBfCtx bf;
	hkiTfCtx tf;
	hkiSqCtx sq;
} hkiCipherCtx;

static int hkiBlockSize( int algo )
{
	switch( algo )
	{
	case 0: case 1: return 16;
	case 2: return 8;
	case 3: return 24;
	case 4: return 8;
	case 5: case 6: return 16;
	case 7: return 16;
	default: return 0;
	}
}

static u32 hkiMaxKey( int algo )
{
	switch( algo )
	{
	case 0: case 1: return 32;
	case 2: return 8;
	case 3: return 24;
	case 4: return 56;
	case 5: case 6: return 32;
	case 7: return 16;
	default: return 0;
	}
}

static int hkiUsesRmd256( int algo )
{
	return algo == 1 || algo == 4 || algo == 6;
}

static int hkiSetKey( int algo, hkiCipherCtx* ctx, const u8* key, u32 keylen )
{
	switch( algo )
	{
	case 0: case 1: return hkiAesSetKey(&ctx->aes, key, keylen);
	case 2: return hkiDesSetKey(&ctx->des, key, keylen);
	case 3: return hki3DesSetKey(&ctx->des3, key, keylen);
	case 4: return hkiBfSetKey(&ctx->bf, key, keylen);
	case 5: case 6: return hkiTfSetKey(&ctx->tf, key, keylen);
	case 7: return hkiSqSetKey(&ctx->sq, key, keylen);
	default: return 0;
	}
}

static void hkiEncBlock( int algo, const hkiCipherCtx* ctx,
                         const u8* in, u8* out )
{
	switch( algo )
	{
	case 0: case 1: hkiAesEnc(&ctx->aes, in, out); break;
	case 2: desBlock(&ctx->des, in, out, 0); break;
	case 3: hki3DesEnc(&ctx->des3, in, out); break;
	case 4: hkiBfEnc(&ctx->bf, in, out); break;
	case 5: case 6: hkiTfEnc(&ctx->tf, in, out); break;
	case 7: hkiSqEnc(&ctx->sq, in, out); break;
	default: break;
	}
}

static void hkiDecBlock( int algo, const hkiCipherCtx* ctx,
                         const u8* in, u8* out )
{
	switch( algo )
	{
	case 0: case 1: hkiAesDec(&ctx->aes, in, out); break;
	case 2: desBlock(&ctx->des, in, out, 1); break;
	case 3: hki3DesDec(&ctx->des3, in, out); break;
	case 4: hkiBfDec(&ctx->bf, in, out); break;
	case 5: case 6: hkiTfDec(&ctx->tf, in, out); break;
	case 7: hkiSqDec(&ctx->sq, in, out); break;
	default: break;
	}
}

int HkiCryptBuffer( int algo, const char* password, int decrypt,
                    unsigned char* data, unsigned long len )
{
	hkiCipherCtx ctx;
	u8 d128[16], d256[32];
	const u8* key;
	u32 keylen, maxkey, plen, bs, off, i;
	u8 state[24], tmp[24], block[24];

	if( algo < 0 || algo > 7 ) return 0;
	if( !data && len ) return 0;
	bs = (u32)hkiBlockSize(algo);
	maxkey = hkiMaxKey(algo);
	plen = password ? (u32)strlen(password) : 0;
	if( hkiUsesRmd256(algo) )
	{
		hkiRipeMd256((const u8*)password, plen, d256);
		key = d256; keylen = 32;
	}
	else
	{
		hkiRipeMd128((const u8*)password, plen, d128);
		key = d128; keylen = 16;
	}
	if( keylen > maxkey ) keylen = maxkey;
	memset(&ctx, 0, sizeof(ctx));
	if( !hkiSetKey(algo, &ctx, key, keylen) )
		return 0;

	memset(block, 0xff, bs);
	memset(state, 0xff, bs);
	off = 0;
	while( len - off >= bs )
	{
		if( !decrypt )
		{
			for( i = 0; i < bs; i++ ) tmp[i] = (u8)(data[off + i] ^ state[i]);
			hkiEncBlock(algo, &ctx, tmp, tmp);
			memcpy(data + off, tmp, bs);
			for( i = 0; i < bs; i++ ) state[i] = (u8)(tmp[i] ^ state[i]);
		}
		else
		{
			memcpy(block, data + off, bs);
			for( i = 0; i < bs; i++ ) tmp[i] = (u8)(block[i] ^ state[i]);
			hkiDecBlock(algo, &ctx, block, block);
			for( i = 0; i < bs; i++ ) data[off + i] = (u8)(block[i] ^ state[i]);
			memcpy(state, tmp, bs);
		}
		off += bs;
	}
	if( off < len )
	{
		u32 rem = (u32)(len - off);
		memcpy(tmp, state, bs);
		hkiEncBlock(algo, &ctx, tmp, tmp);
		for( i = 0; i < rem; i++ ) data[off + i] ^= tmp[i];
		for( i = 0; i < bs; i++ ) state[i] = (u8)(tmp[i] ^ state[i]);
	}
	return 1;
}
