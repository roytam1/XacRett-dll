// HA / LGHA archive reader and CPY/ASC/HSC decoder.
//
// Independent implementation of the HA version-2 container and the two
// arithmetic-coded methods used by LGHA: ASC (LZ77 over a sliding window
// with arithmetic-coded literal/length/position models) and HSC (finite
// context model with escape coding).  All model state is per member.

#include "stdafx.h"
#include "HaDecode.h"
#include "kiutil.h"
#include "zlib/zlib.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef unsigned char  ha_u8;
typedef unsigned short ha_u16;
typedef short          ha_s16;
typedef unsigned long  ha_u32;

#define HA_MAX_PATHSTR 255

// ---------------------------------------------------------------------
// Bounded input + bit/arithmetic decoder
// ---------------------------------------------------------------------

struct HaReader
{
	FILE* fp;
	DWORD left;
	unsigned char buf[4096];
	unsigned int pos;
	unsigned int len;
	bool truncated;
	bool too_far;
	unsigned long overread_bytes;
};

static bool haReaderInit( HaReader* r, FILE* fp, DWORD data_off, DWORD csize )
{
	memset(r, 0, sizeof(*r));
	r->fp = fp;
	r->left = csize;
	if( fseek(fp, (long)data_off, SEEK_SET) != 0 )
		return false;
	return true;
}

static int haReaderByte( HaReader* r )
{
	if( r->pos < r->len )
		return r->buf[r->pos++];
	if( r->left == 0 )
	{
		r->truncated = true;
		r->overread_bytes++;
		// Valid HA arithmetic streams read one or two virtual 0xFF
		// bytes past the end during final normalization; cap that so a
		// corrupt stream cannot spin on EOF bits.
		if( r->overread_bytes > 8 )
			r->too_far = true;
		return -1;
	}
	{
		DWORD want = r->left < (DWORD)sizeof(r->buf)
			? r->left : (DWORD)sizeof(r->buf);
		size_t got = fread(r->buf, 1, want, r->fp);
		if( got != (size_t)want )
		{
			r->left = 0;
			r->truncated = true;
			return -1;
		}
		r->left -= want;
		r->pos = 0;
		r->len = (unsigned int)want;
	}
	return r->buf[r->pos++];
}

struct HaArith
{
	HaReader* in;
	ha_u16 h, l, v;
	unsigned char bitbuf;
	int bitcnt;
	bool overread;
	bool fail;
};

static int haArithBit( HaArith* a )
{
	if( a->in->too_far )
	{
		a->fail = true;
		return 0;
	}
	if( a->bitcnt == 0 )
	{
		int c = haReaderByte(a->in);
		if( c < 0 )
		{
			a->overread = true;
			a->bitbuf = 0xff;
		}
		else
			a->bitbuf = (unsigned char)c;
		a->bitcnt = 8;
	}
	{
		int b = (a->bitbuf >> 7) & 1;
		a->bitbuf = (unsigned char)(a->bitbuf << 1);
		a->bitcnt--;
		return b;
	}
}

static void haArithInit( HaArith* a, HaReader* in )
{
	int b0, b1;
	memset(a, 0, sizeof(*a));
	a->in = in;
	a->h = 0xffff;
	a->l = 0;
	b0 = haReaderByte(in);
	b1 = haReaderByte(in);
	if( b0 < 0 ) { b0 = 0xff; a->overread = true; }
	if( b1 < 0 ) { b1 = 0xff; a->overread = true; }
	a->v = (ha_u16)(((b0 & 0xff) << 8) | (b1 & 0xff));
}

static ha_u16 haArithThreshold( HaArith* a, ha_u16 tot )
{
	ha_u32 r;
	if( a->fail || tot == 0 )
	{
		a->fail = true;
		return 0;
	}
	r = (ha_u32)(a->h - a->l) + 1;
	if( r == 0 )
	{
		a->fail = true;
		return 0;
	}
	{
		ha_u32 val = (ha_u32)(a->v - a->l) + 1;
		return (ha_u16)((val * (ha_u32)tot - 1) / r);
	}
}

static void haArithIn( HaArith* a, ha_u16 low, ha_u16 high, ha_u16 tot )
{
	ha_u32 r;
	if( a->fail )
		return;
	if( tot == 0 || high > tot || low > high )
	{
		a->fail = true;
		return;
	}
	r = (ha_u32)(a->h - a->l) + 1;
	a->h = (ha_u16)((ha_u16)(r * (ha_u32)high / (ha_u32)tot - 1) + a->l);
	a->l = (ha_u16)(a->l + (ha_u16)(r * (ha_u32)low / (ha_u32)tot));
	while( !((a->h ^ a->l) & 0x8000) )
	{
		a->l = (ha_u16)(a->l << 1);
		a->h = (ha_u16)((a->h << 1) | 1);
		a->v = (ha_u16)((a->v << 1) | haArithBit(a));
	}
	while( (a->l & 0x4000) && !(a->h & 0x4000) )
	{
		a->l = (ha_u16)((a->l << 1) & 0x7fff);
		a->h = (ha_u16)((a->h << 1) | 0x8001);
		a->v = (ha_u16)((a->v << 1) ^ 0x8000);
		a->v = (ha_u16)(a->v | haArithBit(a));
	}
}

// ---------------------------------------------------------------------
// Output sink with CRC-32 and exact-size bound
// ---------------------------------------------------------------------

struct HaSink
{
	FILE* fp;
	unsigned long limit;
	DWORD written;
	unsigned long cnt;
	unsigned char buf[32768];
	uLong crc;
	bool ioerr;
};

static void haSinkInit( HaSink* s, FILE* fp, unsigned long limit )
{
	memset(s, 0, sizeof(*s));
	s->fp = fp;
	s->limit = limit;
	s->crc = crc32(0L, Z_NULL, 0);
}

static bool haSinkFlush( HaSink* s )
{
	if( s->cnt )
	{
		if( fwrite(s->buf, 1, s->cnt, s->fp) != s->cnt )
		{
			s->ioerr = true;
			return false;
		}
		s->crc = crc32(s->crc, s->buf, (uInt)s->cnt);
		s->cnt = 0;
	}
	return true;
}

static bool haSinkPut( HaSink* s, unsigned char c )
{
	if( s->ioerr || s->written >= (DWORD)s->limit )
		return false;
	s->buf[s->cnt++] = c;
	s->written++;
	if( s->cnt == sizeof(s->buf) )
		return haSinkFlush(s);
	return true;
}

// ---------------------------------------------------------------------
// ASC method
// ---------------------------------------------------------------------

#define ASC_POSCODES 31200
#define ASC_SLCODES  16
#define ASC_LLCODES  48
#define ASC_LLLEN    16
#define ASC_LLBITS   4
#define ASC_LLMASK   (ASC_LLLEN-1)
#define ASC_LENCODES (ASC_SLCODES + ASC_LLCODES * ASC_LLLEN)
#define ASC_LTCODES  (ASC_SLCODES + ASC_LLCODES)
#define ASC_CTCODES  256
#define ASC_PTCODES  16
#define ASC_LTSTEP   8
#define ASC_MAXLT    (750 * ASC_LTSTEP)
#define ASC_CTSTEP   1
#define ASC_MAXCT    (1000 * ASC_CTSTEP)
#define ASC_PTSTEP   24
#define ASC_MAXPT    (250 * ASC_PTSTEP)
#define ASC_TTSTEP   40
#define ASC_MAXTT    (150 * ASC_TTSTEP)
#define ASC_TTORD    4
#define ASC_TTOMASK  (ASC_TTORD - 1)
#define ASC_LCUTOFF  (3 * ASC_LTSTEP)
#define ASC_CCUTOFF  (3 * ASC_CTSTEP)
#define ASC_CPLEN    8
#define ASC_LPLEN    4

struct HaAsc
{
	ha_u16 ltab[2 * ASC_LTCODES];
	ha_u16 eltab[2 * ASC_LTCODES];
	ha_u16 ptab[2 * ASC_PTCODES];
	ha_u16 ctab[2 * ASC_CTCODES];
	ha_u16 ectab[2 * ASC_CTCODES];
	ha_u16 ttab[ASC_TTORD][2];
	ha_u16 ccnt, pmax, npt;
	ha_u16 ces, les, ttcon;
	unsigned char* ring;
	ha_u16 bbf;
	HaArith* ar;
};

static void haAscTabInit( ha_u16* t, int tl, ha_u16 ival )
{
	int i, j;
	for( i = tl; i < 2 * tl; ++i )
		t[i] = ival;
	for( i = tl - 1, j = (tl << 1) - 2; i; --i, j -= 2 )
		t[i] = (ha_u16)(t[j] + t[j + 1]);
}

static void haAscScale( ha_u16* t, int tl )
{
	int i, j;
	for( i = (tl << 1) - 1; i >= tl; --i )
	{
		if( t[i] > 1 ) t[i] = (ha_u16)(t[i] >> 1);
	}
	for( i = tl - 1, j = (tl << 1) - 2; i; --i, j -= 2 )
		t[i] = (ha_u16)(t[j] + t[j + 1]);
}

static void haAscUpd( ha_u16* t, int tl, ha_u16 maxt, ha_u16 step, int p )
{
	int i;
	for( i = p + tl; i; i >>= 1 )
		t[i] = (ha_u16)(t[i] + step);
	if( t[1] >= maxt )
		haAscScale(t, tl);
}

static void haAscZero( ha_u16* t, int tl, int p )
{
	int i, step;
	step = t[p + tl];
	for( i = p + tl; i; i >>= 1 )
		t[i] = (ha_u16)(t[i] - step);
}

static void haAscModelInit( HaAsc* m )
{
	int i;
	m->ces = ASC_CTSTEP;
	m->les = ASC_LTSTEP;
	m->ccnt = 0;
	m->ttcon = 0;
	m->npt = 1;
	m->pmax = 1;
	for( i = 0; i < ASC_TTORD; ++i )
		m->ttab[i][0] = m->ttab[i][1] = ASC_TTSTEP;
	haAscTabInit(m->ltab, ASC_LTCODES, 0);
	haAscTabInit(m->eltab, ASC_LTCODES, 1);
	haAscTabInit(m->ctab, ASC_CTCODES, 0);
	haAscTabInit(m->ectab, ASC_CTCODES, 1);
	haAscTabInit(m->ptab, ASC_PTCODES, 0);
	haAscUpd(m->ptab, ASC_PTCODES, ASC_MAXPT, ASC_PTSTEP, 0);
}

static void haAscTtScale( HaAsc* m, int con )
{
	m->ttab[con][0] = (ha_u16)(m->ttab[con][0] >> 1);
	if( m->ttab[con][0] == 0 ) m->ttab[con][0] = 1;
	m->ttab[con][1] = (ha_u16)(m->ttab[con][1] >> 1);
	if( m->ttab[con][1] == 0 ) m->ttab[con][1] = 1;
}

static int haAscDecodeTree( HaArith* ar, const ha_u16* t, int codes,
                            ha_u16 total, ha_u16* lt_out )
{
	ha_u16 tv;
	int l;
	ha_u16 lt;
	if( total == 0 ) { ar->fail = true; return -1; }
	tv = haArithThreshold(ar, total);
	if( ar->fail ) return -1;
	l = 2;
	lt = 0;
	for(;;)
	{
		if( (ha_u32)lt + (ha_u32)t[l] <= (ha_u32)tv )
		{
			lt = (ha_u16)(lt + t[l]);
			++l;
		}
		if( l >= codes )
		{
			l -= codes;
			break;
		}
		l <<= 1;
	}
	*lt_out = lt;
	return l;
}

static bool haAscDecode( HaArith* ar, unsigned long olen, HaSink* sink )
{
	HaAsc* m;
	unsigned char* ring;
	bool ok = false;

	m = (HaAsc*)malloc(sizeof(HaAsc));
	if( !m ) return false;
	memset(m, 0, sizeof(*m));
	ring = (unsigned char*)calloc(1, 0x8000);
	if( !ring ) { free(m); return false; }
	m->ring = ring;
	m->ar = ar;
	haAscModelInit(m);
	haArithInit(ar, ar->in);

	for(;;)
	{
		ha_u16 total, i, tv;
		if( ar->fail ) goto done;
		total = (ha_u16)(m->ttab[m->ttcon][0] + m->ttab[m->ttcon][1] + 1);
		tv = haArithThreshold(ar, total);
		i = (ha_u16)(m->ttab[m->ttcon][0] + m->ttab[m->ttcon][1]);
		if( ar->fail ) goto done;
		if( m->ttab[m->ttcon][0] > tv )
		{
			// literal / new character
			ha_u16 tv2, lt;
			int l;
			haArithIn(ar, 0, m->ttab[m->ttcon][0], (ha_u16)(i + 1));
			m->ttab[m->ttcon][0] = (ha_u16)(m->ttab[m->ttcon][0] + ASC_TTSTEP);
			if( i >= ASC_MAXTT ) haAscTtScale(m, m->ttcon);
			m->ttcon = (ha_u16)((m->ttcon << 1) & ASC_TTOMASK);
			if( ar->fail ) goto done;

			tv2 = haArithThreshold(ar, (ha_u16)(m->ctab[1] + m->ces));
			if( ar->fail ) goto done;
			if( tv2 >= m->ctab[1] )
			{
				// escape: new literal from the escape tree
				haArithIn(ar, m->ctab[1],
				          (ha_u16)(m->ctab[1] + m->ces),
				          (ha_u16)(m->ctab[1] + m->ces));
				if( ar->fail ) goto done;
				l = haAscDecodeTree(ar, m->ectab, ASC_CTCODES,
				                    m->ectab[1], &lt);
				if( l < 0 || ar->fail ) goto done;
				haArithIn(ar, lt, (ha_u16)(lt + m->ectab[ASC_CTCODES + l]),
				          m->ectab[1]);
				if( ar->fail ) goto done;
				haAscZero(m->ectab, ASC_CTCODES, l);
				if( m->ectab[1] != 0 ) m->ces = (ha_u16)(m->ces + ASC_CTSTEP);
				else m->ces = 0;
				{
					int k;
					for( k = l <= ASC_CPLEN ? 0 : l - ASC_CPLEN;
					     k < (l + ASC_CPLEN >= ASC_CTCODES - 1
					          ? ASC_CTCODES - 1 : l + ASC_CPLEN);
					     ++k )
					{
						if( m->ectab[ASC_CTCODES + k] )
							haAscUpd(m->ectab, ASC_CTCODES, ASC_MAXCT, 1, k);
					}
				}
			}
			else
			{
				// known literal
				l = haAscDecodeTree(ar, m->ctab, ASC_CTCODES,
				                    (ha_u16)(m->ctab[1] + m->ces), &lt);
				if( l < 0 || ar->fail ) goto done;
				haArithIn(ar, lt, (ha_u16)(lt + m->ctab[ASC_CTCODES + l]),
				          (ha_u16)(m->ctab[1] + m->ces));
				if( ar->fail ) goto done;
			}
			haAscUpd(m->ctab, ASC_CTCODES, ASC_MAXCT, ASC_CTSTEP, l);
			if( m->ctab[ASC_CTCODES + l] == ASC_CCUTOFF )
				m->ces = (ha_u16)(m->ces - (ASC_CTSTEP < m->ces ? ASC_CTSTEP : m->ces - 1));
			// emit literal
			ring[m->bbf] = (unsigned char)l;
			if( !haSinkPut(sink, (unsigned char)l) ) goto done;
			if( ++m->bbf == 0x8000 ) m->bbf = 0;
			if( m->ccnt < ASC_POSCODES ) ++m->ccnt;
		}
		else if( i > tv )
		{
			// match pair: position then length
			ha_u16 p, ls, ex;
			ha_u16 tv2, lt;
			int l, k;
			haArithIn(ar, m->ttab[m->ttcon][0], i, (ha_u16)(i + 1));
			m->ttab[m->ttcon][1] = (ha_u16)(m->ttab[m->ttcon][1] + ASC_TTSTEP);
			if( i >= ASC_MAXTT ) haAscTtScale(m, m->ttcon);
			m->ttcon = (ha_u16)(((m->ttcon << 1) | 1) & ASC_TTOMASK);
			if( ar->fail ) goto done;

			while( m->ccnt > m->pmax )
			{
				haAscUpd(m->ptab, ASC_PTCODES, ASC_MAXPT, ASC_PTSTEP, m->npt);
				m->npt++;
				m->pmax = (ha_u16)(m->pmax << 1);
			}
			l = haAscDecodeTree(ar, m->ptab, ASC_PTCODES, m->ptab[1], &lt);
			if( l < 0 || ar->fail ) goto done;
			haArithIn(ar, lt, (ha_u16)(lt + m->ptab[ASC_PTCODES + l]), m->ptab[1]);
			if( ar->fail ) goto done;
			haAscUpd(m->ptab, ASC_PTCODES, ASC_MAXPT, ASC_PTSTEP, l);
			p = (ha_u16)l;
			if( p > 1 )
			{
				ha_u16 base = 1;
				ha_u16 pl = p;
				ha_u16 lraw;
				ha_u16 q;
				for( ; pl; base = (ha_u16)(base << 1), --pl ) {}
				base = (ha_u16)(base >> 1);
				if( base == (m->pmax >> 1) )
					lraw = (ha_u16)(m->ccnt - (m->pmax >> 1));
				else
					lraw = base;
				q = haArithThreshold(ar, lraw);
				if( ar->fail ) goto done;
				haArithIn(ar, q, (ha_u16)(q + 1), lraw);
				if( ar->fail ) goto done;
				p = (ha_u16)(q + base);
			}
			if( p >= 0x8000 ) goto done;

			// length symbol
			tv2 = haArithThreshold(ar, (ha_u16)(m->ltab[1] + m->les));
			if( ar->fail ) goto done;
			if( tv2 >= m->ltab[1] )
			{
				haArithIn(ar, m->ltab[1],
				          (ha_u16)(m->ltab[1] + m->les),
				          (ha_u16)(m->ltab[1] + m->les));
				if( ar->fail ) goto done;
				l = haAscDecodeTree(ar, m->eltab, ASC_LTCODES,
				                    m->eltab[1], &lt);
				if( l < 0 || ar->fail ) goto done;
				haArithIn(ar, lt, (ha_u16)(lt + m->eltab[ASC_LTCODES + l]),
				          m->eltab[1]);
				if( ar->fail ) goto done;
				haAscZero(m->eltab, ASC_LTCODES, l);
				if( m->eltab[1] != 0 ) m->les = (ha_u16)(m->les + ASC_LTSTEP);
				else m->les = 0;
				for( k = l <= ASC_LPLEN ? 0 : l - ASC_LPLEN;
				     k < (l + ASC_LPLEN >= ASC_LTCODES - 1
				          ? ASC_LTCODES - 1 : l + ASC_LPLEN);
				     ++k )
				{
					if( m->eltab[ASC_LTCODES + k] )
						haAscUpd(m->eltab, ASC_LTCODES, ASC_MAXLT, 1, k);
				}
			}
			else
			{
				l = haAscDecodeTree(ar, m->ltab, ASC_LTCODES,
				                    (ha_u16)(m->ltab[1] + m->les), &lt);
				if( l < 0 || ar->fail ) goto done;
				haArithIn(ar, lt, (ha_u16)(lt + m->ltab[ASC_LTCODES + l]),
				          (ha_u16)(m->ltab[1] + m->les));
				if( ar->fail ) goto done;
			}
			haAscUpd(m->ltab, ASC_LTCODES, ASC_MAXLT, ASC_LTSTEP, l);
			if( m->ltab[ASC_LTCODES + l] == ASC_LCUTOFF )
				m->les = (ha_u16)(m->les - (ASC_LTSTEP < m->les ? ASC_LTSTEP : m->les - 1));
			ls = (ha_u16)l;
			if( ls == ASC_SLCODES - 1 )
				ls = (ha_u16)(ASC_LENCODES - 1);
			else if( ls >= ASC_SLCODES )
			{
				ex = haArithThreshold(ar, ASC_LLLEN);
				if( ar->fail ) goto done;
				haArithIn(ar, ex, (ha_u16)(ex + 1), ASC_LLLEN);
				if( ar->fail ) goto done;
				ls = (ha_u16)(((ls - ASC_SLCODES) << ASC_LLBITS) + ex + ASC_SLCODES - 1);
			}
			ls = (ha_u16)(ls + 3);
			if( m->ccnt < ASC_POSCODES )
			{
				m->ccnt = (ha_u16)(m->ccnt + ls);
				if( m->ccnt > ASC_POSCODES ) m->ccnt = ASC_POSCODES;
			}
			// copy pair
			{
				ha_u16 src, len = ls;
				if( m->bbf > p )
					src = (ha_u16)(m->bbf - 1 - p);
				else
					src = (ha_u16)(0x8000 - 1 - p + m->bbf);
				while( len-- )
				{
					unsigned char c = ring[src];
					ring[m->bbf] = c;
					if( !haSinkPut(sink, c) ) goto done;
					if( ++m->bbf == 0x8000 ) m->bbf = 0;
					if( ++src == 0x8000 ) src = 0;
				}
			}
		}
		else
		{
			haArithIn(ar, i, (ha_u16)(i + 1), (ha_u16)(i + 1));
			if( ar->fail ) goto done;
			break;
		}
		if( ar->fail ) goto done;
	}
	ok = true;
done:
	free(ring);
	free(m);
	return ok;
}

// ---------------------------------------------------------------------
// HSC method
// ---------------------------------------------------------------------

#define HSC_IECLIM  32
#define HSC_NECLIM  5
#define HSC_NECTLIM 4
#define HSC_NECMAX  10
#define HSC_MAXCLEN 4
#define HSC_NUMCON  10000
#define HSC_NUMCFB  32760
#define HSC_ESCTH   3
#define HSC_MAXTVAL 8000
#define HSC_RFMINI  4
#define HSC_HTLEN   16384
#define HSC_NIL     0xffff
#define HSC_ESC     256

struct HaHsc
{
	unsigned char curcon[4];
	ha_u16* ht;
	ha_u16* hp;
	ha_u16* elp;
	ha_u16* eln;
	unsigned char (*con)[4];
	unsigned char* cl;
	unsigned char* cc;
	ha_u16* ft;
	unsigned char* fe;
	ha_u16* fa;
	unsigned char* fc;
	unsigned char* rfm;
	ha_u16* nb;
	ha_u16 elf, ell;
	ha_u16 fcfbl;
	ha_u16 nrel;
	unsigned char cmask[256];
	unsigned char cmstack[256];
	int cmsp;
	unsigned char nec;
	unsigned char iec[HSC_MAXCLEN + 1];
	ha_u16 usp;
	ha_u16 cps[HSC_MAXCLEN + 2];
	ha_u16 as[HSC_MAXCLEN + 2];
	int dropcnt;
	unsigned char maxclen;
	ha_u16 hrt[HSC_HTLEN];
	ha_u16 hs[HSC_MAXCLEN + 1];
	int cslen;
	HaArith* ar;
};

static void haHscFree( HaHsc* m )
{
	if( !m ) return;
	if( m->ht ) free(m->ht);
	if( m->hp ) free(m->hp);
	if( m->elp ) free(m->elp);
	if( m->eln ) free(m->eln);
	if( m->con ) free(m->con);
	if( m->cl ) free(m->cl);
	if( m->cc ) free(m->cc);
	if( m->ft ) free(m->ft);
	if( m->fe ) free(m->fe);
	if( m->fa ) free(m->fa);
	if( m->fc ) free(m->fc);
	if( m->rfm ) free(m->rfm);
	if( m->nb ) free(m->nb);
	free(m);
}

static bool haHscAlloc( HaHsc* m )
{
	m->ht   = (ha_u16*)calloc(HSC_HTLEN, sizeof(ha_u16));
	m->hp   = (ha_u16*)calloc(HSC_NUMCON, sizeof(ha_u16));
	m->elp  = (ha_u16*)calloc(HSC_NUMCON, sizeof(ha_u16));
	m->eln  = (ha_u16*)calloc(HSC_NUMCON, sizeof(ha_u16));
	m->con  = (unsigned char (*)[4])calloc(HSC_NUMCON, sizeof(*m->con));
	m->cl   = (unsigned char*)calloc(HSC_NUMCON, sizeof(unsigned char));
	m->cc   = (unsigned char*)calloc(HSC_NUMCON, sizeof(unsigned char));
	m->ft   = (ha_u16*)calloc(HSC_NUMCON, sizeof(ha_u16));
	m->fe   = (unsigned char*)calloc(HSC_NUMCON, sizeof(unsigned char));
	m->fa   = (ha_u16*)calloc(HSC_NUMCFB, sizeof(ha_u16));
	m->fc   = (unsigned char*)calloc(HSC_NUMCFB, sizeof(unsigned char));
	m->rfm  = (unsigned char*)calloc(HSC_NUMCON, sizeof(unsigned char));
	m->nb   = (ha_u16*)calloc(HSC_NUMCFB, sizeof(ha_u16));
	return m->ht && m->hp && m->elp && m->eln && m->con && m->cl &&
	       m->cc && m->ft && m->fe && m->fa && m->fc && m->rfm && m->nb;
}

static void haHscHash( HaHsc* m, const unsigned char* s, int l, ha_u16* out )
{
	ha_u16 h = 0;
	if( l ) h = m->hrt[s[0]];
	if( l > 1 ) h = m->hrt[(s[1] + h) & (HSC_HTLEN - 1)];
	if( l > 2 ) h = m->hrt[(s[2] + h) & (HSC_HTLEN - 1)];
	if( l > 3 ) h = m->hrt[(s[3] + h) & (HSC_HTLEN - 1)];
	*out = h;
}

static void haHscInitModel( HaHsc* m )
{
	int i;
	long z, l, h, t;
	m->maxclen = HSC_MAXCLEN;
	m->iec[0] = HSC_IECLIM >> 1;
	for( i = 1; i <= HSC_MAXCLEN; ++i ) m->iec[i] = (HSC_IECLIM >> 1) - 1;
	m->dropcnt = HSC_NUMCON / 4;
	m->nec = 0;
	m->nrel = 0;
	m->hs[0] = 0;
	for( i = 0; i < HSC_HTLEN; ++i ) m->ht[i] = HSC_NIL;
	for( i = 0; i < HSC_NUMCON; ++i )
	{
		m->eln[i] = (ha_u16)(i + 1);
		m->elp[i] = (ha_u16)(i - 1);
		m->cl[i] = 0xff;
		m->nb[i] = HSC_NIL;
	}
	m->elf = 0;
	m->ell = HSC_NUMCON - 1;
	for( i = HSC_NUMCON; i < HSC_NUMCFB - 1; ++i ) m->nb[i] = (ha_u16)(i + 1);
	m->nb[i] = HSC_NIL;
	m->fcfbl = HSC_NUMCON;
	m->curcon[3] = m->curcon[2] = m->curcon[1] = m->curcon[0] = 0;
	m->cmsp = 0;
	for( i = 0; i < 256; ++i ) m->cmask[i] = 0;
	for( z = 10, i = 0; i < HSC_HTLEN; ++i )
	{
		h = z / (2147483647L / 16807L);
		l = z % (2147483647L / 16807L);
		t = 16807L * l - (2147483647L % 16807L) * h;
		if( t > 0 ) z = t;
		else z = t + 2147483647L;
		m->hrt[i] = (ha_u16)z & (HSC_HTLEN - 1);
	}
}

static void haHscReleaseCf( HaHsc* m )
{
	int i, j, d;
	do
	{
		do
		{
			if( ++m->nrel == HSC_NUMCON ) m->nrel = 0;
		} while( m->nb[m->nrel] == HSC_NIL );
		for( i = 0; i <= (int)m->usp; ++i )
			if( (m->cps[i] & 0x7fff) == m->nrel ) break;
	} while( i <= (int)m->usp );
	for( i = m->nb[m->nrel], d = m->fa[m->nrel]; i != HSC_NIL; i = m->nb[i] )
		if( m->fa[i] < d ) d = m->fa[i];
	++d;
	if( m->fa[m->nrel] < d )
	{
		for( i = m->nb[m->nrel]; m->fa[i] < d && m->nb[i] != HSC_NIL; i = m->nb[i] ) {}
		m->fa[m->nrel] = m->fa[i];
		m->fc[m->nrel] = m->fc[i];
		j = m->nb[i];
		m->nb[i] = m->fcfbl;
		m->fcfbl = m->nb[m->nrel];
		if( (m->nb[m->nrel] = (ha_u16)j) == HSC_NIL )
		{
			m->cc[m->nrel] = 0;
			m->ft[m->nrel] = m->fa[m->nrel];
			m->fe[m->nrel] = m->ft[m->nrel] < HSC_ESCTH ? 1 : 0;
			return;
		}
	}
	m->fa[m->nrel] = (ha_u16)(m->fa[m->nrel] / d);
	m->ft[m->nrel] = m->fa[m->nrel];
	m->fe[m->nrel] = m->ft[m->nrel] < HSC_ESCTH ? 1 : 0;
	m->cc[m->nrel] = 0;
	for( j = m->nrel, i = m->nb[j]; i != HSC_NIL; )
	{
		if( m->fa[i] < d )
		{
			m->nb[j] = m->nb[i];
			m->nb[i] = m->fcfbl;
			m->fcfbl = (ha_u16)i;
			i = m->nb[j];
		}
		else
		{
			++m->cc[m->nrel];
			m->fa[i] = (ha_u16)(m->fa[i] / d);
			m->ft[m->nrel] = (ha_u16)(m->ft[m->nrel] + m->fa[i]);
			if( m->fa[i] < HSC_ESCTH ) ++m->fe[m->nrel];
			j = i;
			i = m->nb[i];
		}
	}
}

static void haHscMakeContext( HaHsc* m, unsigned char conlen, int c )
{
	ha_u16 nc, i, fp;
	nc = m->ell;
	m->ell = m->elp[nc];
	m->elp[m->elf] = nc;
	m->eln[nc] = m->elf;
	m->elf = nc;
	if( m->cl[nc] != 0xff )
	{
		if( m->cl[nc] == HSC_MAXCLEN && --m->dropcnt == 0 )
			m->maxclen = HSC_MAXCLEN - 1;
		haHscHash(m, m->con[nc], m->cl[nc], &i);
		if( m->ht[i] == nc ) m->ht[i] = m->hp[nc];
		else
		{
			for( i = m->ht[i]; m->hp[i] != nc; i = m->hp[i] ) {}
			m->hp[i] = m->hp[nc];
		}
		if( m->nb[nc] != HSC_NIL )
		{
			for( fp = m->nb[nc]; m->nb[fp] != HSC_NIL; fp = m->nb[fp] ) {}
			m->nb[fp] = m->fcfbl;
			m->fcfbl = m->nb[nc];
		}
	}
	m->nb[nc] = HSC_NIL;
	m->fe[nc] = 1;
	m->ft[nc] = 1;
	m->fa[nc] = 1;
	m->fc[nc] = (unsigned char)c;
	m->rfm[nc] = HSC_RFMINI;
	m->cc[nc] = 0;
	m->cl[nc] = conlen;
	m->con[nc][0] = m->curcon[0];
	m->con[nc][1] = m->curcon[1];
	m->con[nc][2] = m->curcon[2];
	m->con[nc][3] = m->curcon[3];
	haHscHash(m, m->curcon, conlen, &i);
	m->hp[nc] = m->ht[i];
	m->ht[i] = nc;
}

static void haHscElMoveFront( HaHsc* m, ha_u16 cp )
{
	if( cp == m->elf ) return;
	if( cp == m->ell ) m->ell = m->elp[cp];
	else
	{
		m->elp[m->eln[cp]] = m->elp[cp];
		m->eln[m->elp[cp]] = m->eln[cp];
	}
	m->elp[m->elf] = cp;
	m->eln[cp] = m->elf;
	m->elf = cp;
}

static void haHscAddModel( HaHsc* m, int c )
{
	while( m->usp != 0 )
	{
		ha_u16 i = m->as[--m->usp];
		ha_u16 cp = m->cps[m->usp];
		if( cp & 0x8000 )
		{
			cp &= 0x7fff;
			if( m->fcfbl == HSC_NIL ) haHscReleaseCf(m);
			if( m->fcfbl == HSC_NIL ) { m->ar->fail = true; return; }
			m->nb[i] = m->fcfbl;
			i = m->nb[i];
			m->fcfbl = m->nb[m->fcfbl];
			m->nb[i] = HSC_NIL;
			m->fa[i] = 1;
			m->fc[i] = (unsigned char)c;
			++m->cc[cp];
			++m->fe[cp];
		}
		else if( ++m->fa[i] == HSC_ESCTH )
			--m->fe[cp];
		if( (int)(m->fa[i] << 1) < (int)(++m->ft[cp]) / (m->cc[cp] + 1) )
			--m->rfm[cp];
		else if( m->rfm[cp] < HSC_RFMINI )
			++m->rfm[cp];
		if( !m->rfm[cp] || m->ft[cp] >= HSC_MAXTVAL )
		{
			ha_u16 k;
			++m->rfm[cp];
			m->fe[cp] = 0;
			m->ft[cp] = 0;
			for( k = cp; k != HSC_NIL; k = m->nb[k] )
			{
				if( m->fa[k] > 1 )
				{
					m->fa[k] = (ha_u16)(m->fa[k] >> 1);
					m->ft[cp] = (ha_u16)(m->ft[cp] + m->fa[k]);
					if( m->fa[k] < HSC_ESCTH ) ++m->fe[cp];
				}
				else
				{
					++m->ft[cp];
					++m->fe[cp];
				}
			}
		}
	}
}

static int haHscFindNext( HaHsc* m )
{
	int i;
	ha_u16 k, cp;
	for( i = m->cslen - 1; i >= 0; --i )
	{
		k = m->hs[i];
		for( cp = m->ht[k]; cp != HSC_NIL; cp = m->hp[cp] )
		{
			if( m->cl[cp] == i )
			{
				switch( i )
				{
				case 4:
					if( m->curcon[3] != m->con[cp][3] ) break;
					// fall through
				case 3:
					if( m->curcon[2] != m->con[cp][2] ) break;
					// fall through
				case 2:
					if( m->curcon[1] != m->con[cp][1] ) break;
					// fall through
				case 1:
					if( m->curcon[0] != m->con[cp][0] ) break;
					// fall through
				case 0:
					m->cslen = i;
					return cp;
				}
			}
		}
	}
	return HSC_NIL;
}

static int haHscFindLongest( HaHsc* m )
{
	m->hs[1] = m->hrt[m->curcon[0]];
	m->hs[2] = m->hrt[(m->curcon[1] + m->hs[1]) & (HSC_HTLEN - 1)];
	m->hs[3] = m->hrt[(m->curcon[2] + m->hs[2]) & (HSC_HTLEN - 1)];
	m->hs[4] = m->hrt[(m->curcon[3] + m->hs[3]) & (HSC_HTLEN - 1)];
	m->usp = 0;
	while( m->cmsp )
		m->cmask[m->cmstack[--m->cmsp]] = 0;
	m->cslen = HSC_MAXCLEN + 1;
	return haHscFindNext(m);
}

static int haHscAdjEsc( HaHsc* m, int esc, ha_u16 cp )
{
	if( m->ft[cp] == 1 )
		return m->iec[m->cl[cp]] >= (HSC_IECLIM >> 1) ? 2 : 1;
	if( m->cc[cp] == 255 ) return 1;
	if( m->cc[cp] && ((m->cc[cp] + 1) << 1) >= m->ft[cp] )
	{
		esc = (int)(((long)esc * ((m->cc[cp] + 1) << 1)) / m->ft[cp]);
		if( m->cc[cp] + 1 == m->ft[cp] )
			esc += (m->cc[cp] + 1) >> 1;
	}
	return esc ? esc : 1;
}

static bool haHscMaskPush( HaHsc* m, unsigned char c )
{
	if( m->cmsp >= 256 ) { m->ar->fail = true; return false; }
	m->cmstack[m->cmsp++] = c;
	m->cmask[c] = 1;
	return true;
}

static int haHscDecodeFirst( HaHsc* m, ha_u16 cp )
{
	ha_u16 c = cp, tv;
	ha_u16 i;
	int sum, tot, esc, cf = 0;
	int sv;

	esc = haHscAdjEsc(m, m->fe[cp], cp);
	tot = m->ft[cp];
	if( m->nec >= HSC_NECLIM )
	{
		sv = (tot <= HSC_NECTLIM && m->nec == HSC_NECMAX) ? 2 : 1;
		tot <<= sv;
		tv = (ha_u16)(haArithThreshold(m->ar, (ha_u16)(tot + esc)) >> sv);
		if( m->ar->fail ) return HSC_ESC;
		for( c = cp, sum = 0;; c = m->nb[c] )
		{
			if( c == HSC_NIL ) break;
			if( sum + m->fa[c] <= tv ) sum += m->fa[c];
			else
			{
				cf = m->fa[c] << sv;
				break;
			}
		}
		sum <<= sv;
	}
	else
	{
		tv = haArithThreshold(m->ar, (ha_u16)(tot + esc));
		if( m->ar->fail ) return HSC_ESC;
		for( c = cp, sum = 0;; c = m->nb[c] )
		{
			if( c == HSC_NIL ) break;
			if( sum + m->fa[c] <= tv ) sum += m->fa[c];
			else
			{
				cf = m->fa[c];
				break;
			}
		}
	}
	m->usp = 1;
	if( c != HSC_NIL )
	{
		haArithIn(m->ar, (ha_u16)sum, (ha_u16)(sum + cf),
		          (ha_u16)(tot + esc));
		if( m->ar->fail ) return HSC_ESC;
		if( m->ft[cp] == 1 && m->iec[m->cl[cp]] ) --m->iec[m->cl[cp]];
		m->as[0] = c;
		m->cps[0] = cp;
		c = m->fc[c];
		if( m->nec < HSC_NECMAX ) ++m->nec;
	}
	else
	{
		haArithIn(m->ar, (ha_u16)tot, (ha_u16)(tot + esc),
		          (ha_u16)(tot + esc));
		if( m->ar->fail ) return HSC_ESC;
		if( m->ft[cp] == 1 && m->iec[m->cl[cp]] < HSC_IECLIM )
			++m->iec[m->cl[cp]];
		{
			ha_u16 last = cp;
			for( i = cp; i != HSC_NIL; i = m->nb[i] )
			{
				if( !haHscMaskPush(m, m->fc[i]) ) return HSC_ESC;
				last = i;
			}
			m->cps[0] = (ha_u16)(0x8000 | cp);
			m->as[0] = last;
		}
		c = HSC_ESC;
		m->nec = 0;
	}
	return c;
}

static int haHscDecodeRest( HaHsc* m, ha_u16 cp )
{
	ha_u16 c = cp, tv;
	ha_u16 i;
	int sum, tot, esc, cf = 0;

	esc = 0;
	tot = 0;
	for( i = cp; i != HSC_NIL; i = m->nb[i] )
	{
		if( !m->cmask[m->fc[i]] )
		{
			tot += m->fa[i];
			if( m->fa[i] < HSC_ESCTH ) ++esc;
		}
	}
	esc = haHscAdjEsc(m, esc, cp);
	tv = haArithThreshold(m->ar, (ha_u16)(tot + esc));
	if( m->ar->fail ) return HSC_ESC;
	for( c = cp, sum = 0;; c = m->nb[c] )
	{
		if( c == HSC_NIL ) break;
		if( !m->cmask[m->fc[c]] )
		{
			if( sum + m->fa[c] <= tv ) sum += m->fa[c];
			else
			{
				cf = m->fa[c];
				break;
			}
		}
	}
	if( c != HSC_NIL )
	{
		haArithIn(m->ar, (ha_u16)sum, (ha_u16)(sum + cf),
		          (ha_u16)(tot + esc));
		if( m->ar->fail ) return HSC_ESC;
		if( m->ft[cp] == 1 && m->iec[m->cl[cp]] ) --m->iec[m->cl[cp]];
		m->as[m->usp] = c;
		m->cps[m->usp++] = cp;
		c = m->fc[c];
		++m->nec;
	}
	else
	{
		ha_u16 last = cp;
		haArithIn(m->ar, (ha_u16)tot, (ha_u16)(tot + esc),
		          (ha_u16)(tot + esc));
		if( m->ar->fail ) return HSC_ESC;
		if( m->ft[cp] == 1 && m->iec[m->cl[cp]] < HSC_IECLIM )
			++m->iec[m->cl[cp]];
		for( i = cp; i != HSC_NIL; i = m->nb[i] )
		{
			if( !m->cmask[m->fc[i]] )
			{
				if( !haHscMaskPush(m, m->fc[i]) ) return HSC_ESC;
			}
			last = i;
		}
		if( m->usp >= HSC_MAXCLEN + 2 ) { m->ar->fail = true; return HSC_ESC; }
		m->cps[m->usp] = (ha_u16)(0x8000 | cp);
		m->as[m->usp++] = last;
		c = HSC_ESC;
	}
	return c;
}

static int haHscDecodeNew( HaHsc* m )
{
	int tv, sum, c;
	int tot = 257 - m->cmsp;
	tv = haArithThreshold(m->ar, (ha_u16)tot);
	if( m->ar->fail ) return HSC_ESC;
	for( c = 0, sum = 0; c < 256; ++c )
	{
		if( m->cmask[c] ) continue;
		if( sum + 1 <= tv ) ++sum;
		else break;
	}
	haArithIn(m->ar, (ha_u16)sum, (ha_u16)(sum + 1), (ha_u16)tot);
	if( m->ar->fail ) return HSC_ESC;
	return c;
}

static bool haHscDecode( HaArith* ar, unsigned long olen, HaSink* sink )
{
	HaHsc* m;
	bool ok = false;

	m = (HaHsc*)calloc(1, sizeof(HaHsc));
	if( !m ) return false;
	if( !haHscAlloc(m) ) { haHscFree(m); return false; }
	m->ar = ar;
	haHscInitModel(m);
	haArithInit(ar, ar->in);

	for(;;)
	{
		int cp = haHscFindLongest(m);
		int ncmin = cp == HSC_NIL ? 0 : (int)m->cl[cp] + 1;
		int ncmax = (int)m->maxclen + 1;
		int c;
		for(;;)
		{
			if( cp == HSC_NIL )
			{
				c = haHscDecodeNew(m);
				break;
			}
			c = m->cmsp ? haHscDecodeRest(m, (ha_u16)cp)
			            : haHscDecodeFirst(m, (ha_u16)cp);
			if( m->ar->fail ) goto done;
			if( c != HSC_ESC )
			{
				haHscElMoveFront(m, (ha_u16)cp);
				break;
			}
			cp = haHscFindNext(m);
		}
		if( m->ar->fail ) goto done;
		if( c == HSC_ESC ) break;
		haHscAddModel(m, c);
		if( m->ar->fail ) goto done;
		while( ncmax > ncmin )
		{
			--ncmax;
			haHscMakeContext(m, (unsigned char)ncmax, c);
		}
		if( !haSinkPut(sink, (unsigned char)c) ) goto done;
		m->curcon[3] = m->curcon[2];
		m->curcon[2] = m->curcon[1];
		m->curcon[1] = m->curcon[0];
		m->curcon[0] = (unsigned char)c;
	}
	ok = true;
done:
	haHscFree(m);
	return ok;
}

// ---------------------------------------------------------------------
// Container
// ---------------------------------------------------------------------

static ha_u16 haGet16( const unsigned char* p )
{
	return (ha_u16)((ha_u16)p[0] | ((ha_u16)p[1] << 8));
}

static ha_u32 haGet32( const unsigned char* p )
{
	return (ha_u32)p[0] | ((ha_u32)p[1] << 8) |
	       ((ha_u32)p[2] << 16) | ((ha_u32)p[3] << 24);
}

// Standard HA/Unix timestamp -> packed DOS date/time (high word date, low word time).
static DWORD haTimeToDos( DWORD t )
{
	struct tm* lt = kiutil::localtime32( t );
	DWORD date, tim;
	if( !lt ) return 0;
	date = (((DWORD)(lt->tm_year - 80) & 0x7fUL) << 9);
	date |= (((DWORD)(lt->tm_mon + 1) & 0x0fUL) << 5);
	date |= ((DWORD)lt->tm_mday & 0x1fUL);
	tim = (((DWORD)lt->tm_hour & 0x1fUL) << 11);
	tim |= (((DWORD)lt->tm_min & 0x3fUL) << 5);
	tim |= (((DWORD)(lt->tm_sec / 2)) & 0x1fUL);
	return (date << 16) | tim;
}

static bool haValidType( BYTE rawtype, BYTE* method, BYTE* version )
{
	if( rawtype != 0x20 && rawtype != 0x21 && rawtype != 0x22 &&
	    rawtype != 0x2e && rawtype != 0x2f )
		return false;
	*method = (BYTE)(rawtype & 0x0f);
	*version = (BYTE)(rawtype >> 4);
	return true;
}

static bool haMemZString( const unsigned char* buf, unsigned long siz,
                          unsigned long* pos, char* out, int outsz, bool path )
{
	int n = 0;
	for(;;)
	{
		unsigned long p = *pos;
		int c;
		if( p >= siz ) return false;
		c = buf[p];
		(*pos)++;
		if( c == 0 ) break;
		if( n >= outsz - 1 || n >= HA_MAX_PATHSTR ) return false;
		if( path && c == 0xff ) c = '\\';
		out[n++] = (char)c;
	}
	out[n] = 0;
	return true;
}

bool HaCheckBuffer( const unsigned char* buf, unsigned long siz,
                    unsigned long fsize )
{
	WORD count;
	if( !buf || siz < 4 || fsize < 4 ) return false;
	if( buf[0] != 'H' || buf[1] != 'A' ) return false;
	count = haGet16(buf + 2);
	if( count == 0 ) return fsize == 4;
	if( fsize > 0x7fffffffUL ) return false;
	if( (unsigned long)count > (fsize - 4UL) / 20UL + 1UL ) return false;
	if( siz < 24 ) return false;
	{
		unsigned long pos = 4;
		unsigned char raw = buf[pos];
		BYTE method, version;
		DWORD clen, olen;
		char tmp[256];
		if( raw != 0xff )
		{
			if( !haValidType(raw, &method, &version) || version != 2 )
				return false;
			clen = haGet32(buf + pos + 1);
			olen = haGet32(buf + pos + 5);
			if( clen > olen || olen > HA_MAX_MEMBER ) return false;
			if( raw == 0x20 && clen != olen ) return false;
		}
		pos += 17;
		if( !haMemZString(buf, siz, &pos, tmp, (int)sizeof(tmp), true) )
			return false;
		if( !haMemZString(buf, siz, &pos, tmp, (int)sizeof(tmp), false) )
			return false;
		if( pos >= siz ) return false;
		{
			unsigned int mdilen = buf[pos++];
			if( mdilen > 255 || pos + mdilen > siz ) return false;
		}
		if( pos > fsize ) return false;
	}
	return true;
}

static bool haReadZString( FILE* f, DWORD* pos, DWORD fsize,
                          char* out, int outsz, bool path )
{
	int n = 0;
	for(;;)
	{
		int c;
		if( *pos >= fsize ) return false;
		c = fgetc(f);
		(*pos)++;
		if( c == EOF ) return false;
		if( c == 0 ) break;
		if( n >= outsz - 1 || n >= HA_MAX_PATHSTR ) return false;
		if( path && c == 0xff ) c = '\\';
		out[n++] = (char)c;
	}
	out[n] = 0;
	return true;
}

void HaClose( HaArchive* ar )
{
	if( !ar ) return;
	if( ar->fp ) { fclose(ar->fp); ar->fp = NULL; }
	if( ar->files ) { delete [] ar->files; ar->files = NULL; }
	ar->nfile = 0;
	ar->file_size = 0;
}

bool HaOpen( const char* path, HaArchive* ar )
{
	FILE* f = NULL;
	long sz;
	DWORD fsize;
	WORD count;
	unsigned char sh[4];
	HaMember* files = NULL;
	DWORD pos;
	unsigned long live;

	if( !ar ) return false;
	memset(ar, 0, sizeof(*ar));
	if( !path ) return false;
	f = ::fopen(path, "rb");
	if( !f ) return false;
	if( fseek(f, 0, SEEK_END) != 0 ) { fclose(f); return false; }
	sz = ftell(f);
	if( sz < 4 || (unsigned long)sz > 0x7fffffffUL ) { fclose(f); return false; }
	fsize = (DWORD)sz;
	if( fseek(f, 0, SEEK_SET) != 0 || fread(sh, 1, 4, f) != 4 )
		{ fclose(f); return false; }
	if( sh[0] != 'H' || sh[1] != 'A' ) { fclose(f); return false; }
	count = haGet16(sh + 2);
	if( count == 0 )
	{
		fclose(f);
		return fsize == 4;
	}
	if( (DWORD)count > (fsize - 4UL) / 20UL + 1UL )
	{
		fclose(f);
		return false;
	}
	files = new HaMember[count];
	if( !files ) { fclose(f); return false; }
	memset(files, 0, sizeof(HaMember) * count);
	pos = 4;
	live = 0;
	while( pos < fsize )
	{
		unsigned char h[17];
		unsigned char raw;
		DWORD clen, olen, crc, htime;
		char spath[256], sname[256];
		DWORD path_len, name_len;
		unsigned char mi[255];
		int mdilen, mdtype;
		unsigned char attr;
		WORD attr16;
		DWORD hpos = pos;
		bool deleted;

		if( pos > fsize || fsize - pos < 17 ) goto fail;
		if( fread(h, 1, 17, f) != 17 ) goto fail;
		pos += 17;
		raw = h[0];
		deleted = (raw == 0xff);
		clen = haGet32(h + 1);
		olen = haGet32(h + 5);
		crc = haGet32(h + 9);
		htime = haGet32(h + 13);
		if( !deleted )
		{
			BYTE method, version;
			if( !haValidType(raw, &method, &version) || version != 2 )
				goto fail;
			if( clen > olen || olen > HA_MAX_MEMBER ) goto fail;
			if( raw == 0x20 && clen != olen ) goto fail;
		}
		if( !haReadZString(f, &pos, fsize, spath, (int)sizeof(spath), true) )
			goto fail;
		if( !haReadZString(f, &pos, fsize, sname, (int)sizeof(sname), false) )
			goto fail;
		if( pos > fsize || fsize - pos < 1 ) goto fail;
		mdilen = fgetc(f);
		if( mdilen < 0 ) goto fail;
		pos++;
		if( mdilen > 0 )
		{
			if( pos > fsize || fsize - pos < (DWORD)mdilen ) goto fail;
			if( fread(mi, 1, (size_t)mdilen, f) != (size_t)mdilen )
				goto fail;
			pos += mdilen;
		}
		mdtype = (mdilen > 0) ? mi[0] : 0;
		if( mdtype == 1 && mdilen >= 2 )
		{
			attr = mi[1];
			attr16 = attr;
		}
		else if( mdtype == 2 && mdilen >= 7 )
		{
			unsigned int mode;
			attr16 = (WORD)(mi[1] | ((WORD)mi[2] << 8));
			mode = attr16;
			attr = 0;
			if( (mode & 0xf000U) == 0x4000U ) attr |= 0x10;
			else attr |= 0x20;
			if( !(mode & 0x0080U) ) attr |= 0x01;
		}
		else
		{
			attr = ((raw & 0x0f) == 0x0e) ? 0x10 : 0x20;
			attr16 = attr;
		}

		if( deleted )
		{
			if( clen > fsize - pos ) goto fail;
			pos += clen;
			if( fseek(f, (long)pos, SEEK_SET) != 0 ) goto fail;
			continue;
		}

		path_len = (DWORD)strlen(spath);
		name_len = (DWORD)strlen(sname);
		if( name_len == 0 || path_len > HA_MAX_PATHSTR || name_len > HA_MAX_PATHSTR )
			goto fail;
		if( (raw == 0x21 || raw == 0x22) && olen == 0 && clen != 0 )
			goto fail;
		if( clen > fsize - pos ) goto fail;
		if( path_len + name_len >= HA_MAX_NAME ) goto fail;

		{
			HaMember* m = &files[live];
			m->rawtype = raw;
			m->method = (BYTE)(raw & 0x0f);
			m->version = (BYTE)(raw >> 4);
			m->csize = clen;
			m->usize = olen;
			m->crc = crc;
			m->ha_time = htime;
			m->attr = attr;
			m->attr16 = attr16;
			m->mdilen = (BYTE)mdilen;
			m->mdtype = (BYTE)mdtype;
			m->data_off = pos;
			{
				DWORD dt = haTimeToDos(htime);
				m->ddate = (WORD)(dt >> 16);
				m->dtime = (WORD)(dt & 0xffff);
			}
			m->isdir = (BYTE)(((raw & 0x0f) == 0x0e) ||
			                  (attr & 0x10) ||
			                  (mdtype == 2 && mdilen >= 7 &&
			                   ((attr16 & 0xf000U) == 0x4000U)) ? 1 : 0);
			m->is_special = (BYTE)(((raw & 0x0f) == 0x0f) ||
			                       (mdtype == 2 && mdilen >= 7 &&
			                        (((attr16 & 0xf000U) == 0x1000U) ||
			                         ((attr16 & 0xf000U) == 0x2000U) ||
			                         ((attr16 & 0xf000U) == 0x6000U) ||
			                         ((attr16 & 0xf000U) == 0xa000U) ||
			                         ((attr16 & 0xf000U) == 0xc000U))) ? 1 : 0);
			memcpy(m->name, spath, path_len);
			memcpy(m->name + path_len, sname, name_len + 1);
		}
		live++;
		pos += clen;
		if( fseek(f, (long)pos, SEEK_SET) != 0 ) goto fail;
	}
	if( pos != fsize || live != count ) goto fail;
	ar->fp = f;
	ar->files = files;
	ar->nfile = count;
	ar->file_size = fsize;
	return true;

fail:
	delete [] files;
	fclose(f);
	return false;
}

const char* HaMethodName( BYTE rawtype )
{
	switch( rawtype )
	{
	case 0x20: return "stored";
	case 0x21: return "asc";
	case 0x22: return "hsc";
	case 0x2e: return "dir";
	case 0x2f: return "special";
	default: return "?";
	}
}

static bool haExtractSpecial( HaArchive* ar, HaMember* m, const char* outpath )
{
	DWORD n = m->csize;
	unsigned char* buf = NULL;
	DWORD outlen = n;
	FILE* out;
	bool ok = true;

	if( n > HA_MAX_MEMBER ) return false;
	if( m->data_off > ar->file_size || n > ar->file_size - m->data_off )
		return false;
	if( n > 0 )
	{
		buf = new unsigned char[(size_t)n + 1];
		if( !buf ) return false;
		if( fseek(ar->fp, (long)m->data_off, SEEK_SET) != 0 ||
		    fread(buf, 1, (size_t)n, ar->fp) != (size_t)n )
		{
			delete [] buf;
			return false;
		}
		buf[n] = 0;
	}
	if( m->mdtype == 2 && m->mdilen >= 7 )
	{
		unsigned int type = m->attr16 & 0xf000U;
		if( type == 0xa000U )
		{
			if( n > 0 && buf[n-1] == 0 ) outlen = n - 1;
		}
		else if( type == 0x1000U )
			outlen = 0;
		else if( type == 0x2000U || type == 0x6000U )
			outlen = n;
		else
			outlen = 0;
	}
	out = ::fopen(outpath, "wb");
	if( !out )
	{
		if( buf ) delete [] buf;
		return false;
	}
	if( outlen > 0 )
	{
		if( ::fwrite(buf, 1, (size_t)outlen, out) != (size_t)outlen )
			ok = false;
	}
	if( ::fclose(out) != 0 ) ok = false;
	if( buf ) delete [] buf;
	if( !ok ) DeleteFileA(outpath);
	return ok;
}

bool HaExtractMember( HaArchive* ar, unsigned long index, const char* outpath )
{
	HaMember* m;
	FILE* out = NULL;
	HaSink sink;
	HaReader rd;
	HaArith arith;
	bool ok = false;

	if( !ar || !ar->fp || !outpath || index >= ar->nfile ) return false;
	m = &ar->files[index];
	if( m->isdir ) return false;
	if( m->is_special ) return haExtractSpecial( ar, m, outpath );
	if( m->usize > HA_MAX_MEMBER || m->csize > HA_MAX_MEMBER ) return false;
	if( m->rawtype == 0x20 && m->csize != m->usize ) return false;
	out = ::fopen(outpath, "wb");
	if( !out ) return false;
	haSinkInit(&sink, out, (unsigned long)m->usize);

	if( m->rawtype == 0x20 )
	{
		if( fseek(ar->fp, (long)m->data_off, SEEK_SET) != 0 ) goto fail;
		{
			DWORD left = m->csize;
			unsigned char buf[8192];
			while( left )
			{
				DWORD want = left > sizeof(buf) ? (DWORD)sizeof(buf) : left;
				size_t got = fread(buf, 1, want, ar->fp);
				DWORD k;
				if( got != (size_t)want ) goto fail;
				for( k = 0; k < want; ++k )
					if( !haSinkPut(&sink, buf[k]) ) goto fail;
				left -= want;
			}
		}
		ok = true;
	}
	else if( m->rawtype == 0x21 || m->rawtype == 0x22 )
	{
		if( m->usize == 0 )
		{
			if( m->csize != 0 ) goto fail;
			ok = true;
		}
		else
		{
			if( m->csize == 0 ) goto fail;
			if( !haReaderInit(&rd, ar->fp, m->data_off, m->csize) )
				goto fail;
			if( m->rawtype == 0x21 )
			{
				arith.in = &rd;
				ok = haAscDecode(&arith, (unsigned long)m->usize, &sink);
			}
			else
			{
				arith.in = &rd;
				ok = haHscDecode(&arith, (unsigned long)m->usize, &sink);
			}
		}
	}
	else
		goto fail;

	if( !ok ) goto fail;
	if( !haSinkFlush(&sink) ) goto fail;
	if( sink.ioerr ) goto fail;
	if( sink.written != m->usize ) goto fail;
	if( (DWORD)sink.crc != m->crc ) goto fail;
	fclose(out);
	return true;

fail:
	if( out ) fclose(out);
	DeleteFile(outpath);
	return false;
}
