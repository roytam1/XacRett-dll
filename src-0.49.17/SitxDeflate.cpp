// StuffItX raw DEFLATE variant.  Clean-room implementation.

#include "stdafx.h"
#include "SitxDeflate.h"

#define SITX_MAXBITS 15
#define SITX_MAXSYMS (288+64)
#define SITX_WSIZE  32768

struct SitxBits
{
	const BYTE *d;
	DWORD len;
	unsigned __int64 pos;
	bool failed;
};

static DWORD sx_bits_read( SitxBits *b, int n )
{
	DWORD v = 0;
	int i;
	if( b->failed || n<0 || n>32 ) { b->failed=true; return 0; }
	for( i=0; i<n; i++ )
	{
		unsigned __int64 byte = b->pos >> 3;
		DWORD bit;
		if( byte>=b->len ) { b->failed=true; return v; }
		bit = (b->d[(DWORD)byte] >> (DWORD)(b->pos & 7)) & 1;
		b->pos++;
		v |= bit << i;
	}
	return v;
}

struct SitxHuff
{
	int *sym;
	int len[SITX_MAXSYMS];
	int n;
};

static bool sx_huff_init( SitxHuff *h )
{
	int i, j;
	h->sym = new int[(SITX_MAXBITS+1)*(1<<SITX_MAXBITS)];
	if( !h->sym ) return false;
	for( j=0; j<(SITX_MAXBITS+1)*(1<<SITX_MAXBITS); j++ ) h->sym[j] = -1;
	for( i=0; i<SITX_MAXSYMS; i++ ) h->len[i] = 0;
	h->n = 0;
	return true;
}
static void sx_huff_free( SitxHuff *h )
{
	if( h->sym ) { delete [] h->sym; h->sym = NULL; }
}
#define SX_SYM(h,l,c) ((h)->sym[(l)*(1<<SITX_MAXBITS) + ((c) & ((1u<<(l))-1))])

static void sx_huff_build( SitxHuff *h )
{
	DWORD code = 0;
	int l, i;
	for( l=1; l<=SITX_MAXBITS; l++ )
	{
		for( i=0; i<h->n; i++ )
		{
			if( h->len[i]!=l ) continue;
			// Real StuffItX streams can over-subscribe a canonical table.
			// The first code assigned to a colliding slot owns it.
			if( SX_SYM(h,l,code)<0 ) SX_SYM(h,l,code) = i;
			code++;
		}
		code <<= 1;
	}
}

static int sx_huff_decode( SitxHuff *h, SitxBits *b )
{
	DWORD code = 0;
	int l;
	if( b->failed ) return -1;
	for( l=1; l<=SITX_MAXBITS; l++ )
	{
		code = (code<<1) | sx_bits_read(b,1);
		if( b->failed ) return -1;
		{
			int s = SX_SYM(h,l,code);
			if( s>=0 ) return s;
		}
	}
	return -1;
}

static const unsigned char SX_CLEN_ORDER[19] = {
	16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
};
static const short SX_LEN_BASE[29] = {
	3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
};
static const unsigned char SX_LEN_EXTRA[29] = {
	0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
};
static const short SX_DIST_BASE[30] = {
	1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
	1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
};
static const unsigned char SX_DIST_EXTRA[30] = {
	0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
};

struct SitxOut
{
	BYTE win[SITX_WSIZE];
	DWORD winpos;
	BYTE buf[65536];
	int used;
	SitxDefWriteFn write;
	void *ctx;
	DWORD limit;
};

static void sx_emit( SitxOut *o, BYTE b )
{
	o->buf[o->used++] = b;
	o->win[o->winpos & (SITX_WSIZE-1)] = b;
	o->winpos++;
	if( o->used==(int)sizeof(o->buf) )
	{
		o->write( o->ctx, o->buf, o->used );
		o->used = 0;
	}
}

static bool sx_huffman_block( SitxBits *b, SitxOut *o, DWORD type,
							  bool *stopped )
{
	SitxHuff litlen, dist, clen;
	DWORD hlit = 0, hdist = 0, hclen = 0, total = 0, k;
	int sym, prev = 0, i;
	bool ok = false;

	litlen.sym = dist.sym = clen.sym = NULL;
	*stopped = false;

	if( type==1 )
	{
		if( !sx_huff_init(&litlen) || !sx_huff_init(&dist) ) goto done;
		for( i=0; i<144; i++ ) litlen.len[i] = 8;
		for( i=144; i<256; i++ ) litlen.len[i] = 9;
		for( i=256; i<280; i++ ) litlen.len[i] = 7;
		for( i=280; i<288; i++ ) litlen.len[i] = 8;
		litlen.n = 288;
		for( i=0; i<30; i++ ) dist.len[i] = 5;
		dist.n = 30;
	}
	else if( type==2 )
	{
		hlit = sx_bits_read(b,5)+257;
		hdist = sx_bits_read(b,6)+1;	// StuffItX: 6 bits
		hclen = sx_bits_read(b,4)+4;
		if( b->failed || hlit+hdist>SITX_MAXSYMS ) goto done;
		if( !sx_huff_init(&clen) ) goto done;
		for( k=0; k<hclen; k++ )
			clen.len[SX_CLEN_ORDER[k]] = (int)sx_bits_read(b,3);
		if( b->failed ) goto done;
		clen.n = 19;
		sx_huff_build(&clen);

		if( !sx_huff_init(&litlen) ) goto done;
		total = hlit+hdist;
		for( k=0; k<total; )
		{
			DWORD n;
			sym = sx_huff_decode(&clen,b);
			if( sym<0 ) goto done;
			if( sym<16 )
			{
				prev = sym;
				litlen.len[k++] = sym;
			}
			else if( sym==16 )
			{
				n = sx_bits_read(b,2)+3;
				if( b->failed || k==0 ) goto done;
				// StuffItX permits the final repeat to overrun the
				// declared table; clamp it to the allocated lengths.
				if( n>total-k ) n = total-k;
				while( n-- ) litlen.len[k++] = prev;
			}
			else
			{
				n = sx_bits_read(b,sym==17?3:7)+(sym==17?3:11);
				if( b->failed ) goto done;
				if( n>total-k ) n = total-k;
				while( n-- ) litlen.len[k++] = 0;
			}
		}
		sx_huff_free(&clen);

		litlen.n = (int)hlit;
		sx_huff_build(&litlen);
		if( !sx_huff_init(&dist) ) goto done;
		for( k=0; k<hdist; k++ ) dist.len[k] = litlen.len[hlit+k];
		dist.n = (int)hdist;
		sx_huff_build(&dist);
	}
	else
		goto done;

	if( type==1 )
	{
		sx_huff_build(&litlen);
		sx_huff_build(&dist);
	}

	for(;;)
	{
		sym = sx_huff_decode(&litlen,b);
		if( sym<0 ) goto done;
		if( sym<256 )
		{
			sx_emit(o,(BYTE)sym);
		}
		else if( sym==256 )
			break;
		else
		{
			int li = sym-257;
			int ds, ln;
			DWORD distv;
			if( li<0 || li>=29 ) goto done;
			ln = SX_LEN_BASE[li] + (int)sx_bits_read(b,SX_LEN_EXTRA[li]);
			if( b->failed ) goto done;
			ds = sx_huff_decode(&dist,b);
			if( ds<0 || ds>=30 ) goto done;
			distv = SX_DIST_BASE[ds] + sx_bits_read(b,SX_DIST_EXTRA[ds]);
			if( b->failed || distv==0 || distv>o->winpos ) goto done;
			while( ln-- > 0 )
			{
				BYTE by;
				if( o->winpos==0xFFFFFFFF ) goto done;
				by = o->win[(o->winpos-distv) & (SITX_WSIZE-1)];
				sx_emit(o,by);
				if( o->winpos>=o->limit && o->limit ) { *stopped=true; break; }
			}
			if( *stopped ) break;
		}
		if( o->limit && o->winpos>=o->limit ) { *stopped=true; break; }
	}
	ok = true;
done:
	sx_huff_free(&clen);
	sx_huff_free(&litlen);
	sx_huff_free(&dist);
	return ok;
}

bool SitxInflate( const BYTE *src, DWORD srclen,
				  SitxDefWriteFn write, void *ctx, DWORD maxOut )
{
	SitxBits b;
	SitxOut o;
	bool final = false;

	if( !src || !write || !srclen ) return false;
	b.d = src; b.len = srclen; b.pos = 0; b.failed = false;
	memset( &o, 0, sizeof(o) );
	o.write = write; o.ctx = ctx; o.limit = maxOut;

	while( !final )
	{
		DWORD type;
		if( b.failed ) return false;
		final = sx_bits_read(&b,1)!=0;
		type = sx_bits_read(&b,2);
		if( b.failed ) return false;
		if( type==0 )
		{
			unsigned __int64 byte;
			DWORD len, nlen;
			b.pos = (b.pos+7) & ~(unsigned __int64)7;
			byte = b.pos >> 3;
			if( byte>b.len || b.len-byte<4 ) return false;
			len = (DWORD)src[(DWORD)byte] | ((DWORD)src[(DWORD)byte+1]<<8);
			nlen = (DWORD)src[(DWORD)byte+2] | ((DWORD)src[(DWORD)byte+3]<<8);
			if( (len^nlen)!=0xFFFF ) return false;
			b.pos += 32;
			for( ; len>0; len-- )
			{
				byte = b.pos >> 3;
				if( byte>=b.len ) return false;
				sx_emit(&o,src[(DWORD)byte]);
				b.pos += 8;
				if( o.limit && o.winpos>=o.limit ) { final=true; break; }
			}
			continue;
		}
		if( type==3 ) return false;
		{
			bool stopped;
			if( !sx_huffman_block(&b,&o,type,&stopped) ) return false;
			if( stopped ) final = true;
		}
	}
	if( maxOut && o.winpos!=maxOut ) return false;
	if( o.used ) write( o.ctx, o.buf, o.used );
	return true;
}
