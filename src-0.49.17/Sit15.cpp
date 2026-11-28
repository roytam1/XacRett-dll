// StuffIt classic method 15 (Arsenic).  Clean-room C implementation from
// the format description in the LGPL-3.0 newtua-stuffit reference.
// Tables are data-only (Sit15Tables.h).

#include "stdafx.h"
#include "StuffItCodec.h"
#include "Sit15Tables.h"

#define SIT15_ONE	(1UL << 25)
#define SIT15_HALF	(1UL << 24)

struct Sit15Bits
{
	const BYTE *data;
	DWORD len;
	DWORD bitpos;
};

static DWORD s15_bit( Sit15Bits *b )
{
	DWORD byte, bit;
	if( b->bitpos == 0xFFFFFFFFUL ) return 0;
	byte = b->bitpos >> 3;
	if( byte>=b->len ) return 0;	// reference pads missing bits with zeros
	bit = (b->data[byte] >> (7 - (b->bitpos & 7))) & 1;
	b->bitpos++;
	return bit;
}

static DWORD s15_long( Sit15Bits *b, int n )
{
	DWORD v = 0;
	int i;
	for( i=0; i<n; i++ ) v = (v<<1) | s15_bit(b);
	return v;
}

struct Sit15Model
{
	int first, increment, limit, total;
	int freqs[256];
	int num;
};

static void s15_model_init( Sit15Model *m, int first, int last,
							int inc, int limit )
{
	int i;
	m->first = first;
	m->increment = inc;
	m->limit = limit;
	m->num = last-first+1;
	for( i=0; i<m->num; i++ ) m->freqs[i] = inc;
	m->total = inc * m->num;
}

static void s15_model_reset( Sit15Model *m )
{
	int i;
	for( i=0; i<m->num; i++ ) m->freqs[i] = m->increment;
	m->total = m->increment * m->num;
}

static void s15_model_increase( Sit15Model *m, int idx )
{
	if( idx<0 || idx>=m->num ) return;
	m->freqs[idx] += m->increment;
	m->total += m->increment;
	if( m->total>m->limit )
	{
		int i;
		m->total = 0;
		for( i=0; i<m->num; i++ )
		{
			m->freqs[i] = (m->freqs[i]+1)>>1;
			m->total += m->freqs[i];
		}
	}
}

struct Sit15Coder
{
	DWORD range, code;
};

static int s15_next_symbol( Sit15Coder *c, Sit15Bits *b, Sit15Model *m )
{
	DWORD frequency, factor, lowincr;
	int cum = 0, n = 0;

	if( m->total<=0 ) return -1;
	factor = c->range / (DWORD)m->total;
	frequency = c->code / factor;
	while( n<m->num-1 )
	{
		if( (DWORD)(cum + m->freqs[n])>frequency ) break;
		cum += m->freqs[n];
		n++;
	}
	lowincr = factor * (DWORD)cum;
	c->code -= lowincr;
	if( cum + m->freqs[n]==m->total ) c->range -= lowincr;
	else c->range = (DWORD)m->freqs[n] * factor;
	while( c->range<=SIT15_HALF )
	{
		c->range <<= 1;
		c->code = (c->code<<1) | s15_bit(b);
	}
	s15_model_increase( m, n );
	return m->first + n;
}

static DWORD s15_bitstring( Sit15Coder *c, Sit15Bits *b,
							Sit15Model *m, int nbits )
{
	DWORD res = 0;
	int i;
	for( i=0; i<nbits; i++ )
		if( s15_next_symbol(c,b,m)!=0 ) res |= 1UL<<i;
	return res;
}

static void s15_inverse_bwt( const BYTE *block, int n, DWORD *transform )
{
	DWORD counts[256], cumulative[256];
	DWORD total = 0;
	int i;
	for( i=0; i<256; i++ ) { counts[i]=0; cumulative[i]=0; }
	for( i=0; i<n; i++ ) counts[block[i]]++;
	for( i=0; i<256; i++ )
	{
		cumulative[i] = total;
		total += counts[i];
		counts[i] = 0;
	}
	for( i=0; i<n; i++ )
	{
		int by = block[i];
		transform[cumulative[by] + counts[by]] = (DWORD)i;
		counts[by]++;
	}
}

static void s15_mtf_reset( WORD *table )
{
	int i;
	for( i=0; i<256; i++ ) table[i] = (WORD)i;
}

static BYTE s15_mtf_decode( WORD *table, int symbol )
{
	WORD res;
	int i;
	if( symbol<0 || symbol>255 ) symbol = 255;
	res = table[symbol];
	for( i=symbol; i>0; i-- ) table[i] = table[i-1];
	table[0] = res;
	return (BYTE)res;
}

bool Sit15Decode( const BYTE *src, DWORD srclen, BYTE *out, DWORD outlen )
{
	Sit15Bits bits;
	Sit15Coder coder;
	Sit15Model initial, selector, mtfmodels[7];
	WORD mtf[256];
	BYTE *block = NULL;
	DWORD *transform = NULL;
	int blockbits, blocksize = 0, numbytes = 0;
	DWORD bytecount = 0, transformindex = 0;
	int randomized = 0, endofblocks = 0;
	DWORD randindex = 0, randcount = 0;
	int repeat = 0, count = 0;
	BYTE last = 0;
	DWORD o = 0;
	bool ok = false;

	if( outlen==0 ) return true;
	bits.data = src; bits.len = srclen; bits.bitpos = 0;
	coder.range = SIT15_ONE;
	coder.code = s15_long( &bits, 26 );

	s15_model_init( &initial, 0, 1, 1, 256 );
	s15_model_init( &selector, 0, 10, 8, 1024 );
	{
		static const struct { int f,l,i,lim; } defs[7] = {
			{2,3,8,1024},{4,7,4,1024},{8,15,4,1024},{16,31,4,1024},
			{32,63,2,1024},{64,127,2,1024},{128,255,1,1024} };
		int k;
		for( k=0; k<7; k++ )
			s15_model_init( &mtfmodels[k], defs[k].f, defs[k].l, defs[k].i, defs[k].lim );
	}
	s15_mtf_reset( mtf );

	if( s15_bitstring(&coder,&bits,&initial,8)!='A' ) goto done;
	if( s15_bitstring(&coder,&bits,&initial,8)!='s' ) goto done;
	blockbits = (int)s15_bitstring(&coder,&bits,&initial,4) + 9;
	if( blockbits>24 ) goto done;
	blocksize = 1<<blockbits;
	block = (BYTE*)new BYTE[blocksize];
	transform = (DWORD*)new DWORD[blocksize];
	endofblocks = s15_next_symbol(&coder,&bits,&initial)!=0;

	while( o<outlen )
	{
		BYTE outbyte;
		if( repeat>0 )
		{
			repeat--;
			outbyte = last;
		}
		else
		{
			bool emitted = false;
			while( !emitted )
			{
				if( bytecount>=(DWORD)numbytes )
				{
					int sel, symbol;
					DWORD nb = 0;
					if( endofblocks ) goto done;
					s15_mtf_reset( mtf );
					randomized = s15_next_symbol(&coder,&bits,&initial);
					transformindex = s15_bitstring(&coder,&bits,&initial,blockbits);
					for(;;)
					{
						sel = s15_next_symbol(&coder,&bits,&selector);
						if( sel<0 ) goto done;
						if( sel==0 || sel==1 )
						{
							__int64 zerostate = 1, zerocount = 0;
							while( sel<2 )
							{
								if( sel==0 ) zerocount += zerostate;
								else zerocount += 2*zerostate;
								zerostate *= 2;
								sel = s15_next_symbol(&coder,&bits,&selector);
								if( sel<0 ) goto done;
							}
							if( zerocount>(__int64)(blocksize-(int)nb) ) goto done;
							{
								BYTE fill = s15_mtf_decode( mtf, 0 );
								__int64 k;
								for( k=0; k<zerocount; k++ ) block[nb++] = fill;
							}
						}
						if( sel==10 ) break;
						if( sel==2 ) symbol = 1;
						else
						{
							if( sel<3 || sel>9 ) goto done;
							symbol = s15_next_symbol(&coder,&bits,&mtfmodels[sel-3]);
							if( symbol<0 ) goto done;
						}
						if( nb>=(DWORD)blocksize ) goto done;
						block[nb++] = s15_mtf_decode( mtf, symbol );
					}
					if( transformindex>=nb ) goto done;
					s15_model_reset( &selector );
					for( sel=0; sel<7; sel++ ) s15_model_reset( &mtfmodels[sel] );
					if( s15_next_symbol(&coder,&bits,&initial)!=0 )
					{
						s15_bitstring( &coder, &bits, &initial, 32 );	// internal CRC, not verified
						endofblocks = 1;
					}
					numbytes = (int)nb;
					s15_inverse_bwt( block, numbytes, transform );
					bytecount = 0;
					count = 0;
					last = 0;
					randindex = 0;
					randcount = SIT15_RANDOMIZATION_TABLE[0];
				}

				transformindex = transform[transformindex];
				{
					int by = block[transformindex];
					if( randomized && randcount==bytecount )
					{
						by ^= 1;
						randindex = (randindex+1)&255;
						randcount += SIT15_RANDOMIZATION_TABLE[randindex];
					}
					bytecount++;
					if( count==4 )
					{
						count = 0;
						if( by==0 ) continue;
						repeat = by-1;
						outbyte = last;
						emitted = true;
					}
					else
					{
						if( by==last ) count++;
						else { count = 1; last = (BYTE)by; }
						outbyte = (BYTE)by;
						emitted = true;
					}
				}
			}
		}
		out[o++] = outbyte;
	}
	ok = true;
done:
	if( transform ) delete [] transform;
	if( block ) delete [] block;
	return ok;
}
