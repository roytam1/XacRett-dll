// Shared StuffIt primitives.  See StuffItCodec.h.

#include "stdafx.h"
#include "StuffItCodec.h"

#define SIT_MAX_TREE_NODES	65536

// ---------------------------------------------------------------- RC4
void SitRc4Init( SitRc4 *rc, const BYTE *key, int keylen )
{
	int i;
	BYTE j = 0;

	if( keylen<=0 ) keylen = 1;	// the format never keys with an empty string
	for( i=0; i<256; i++ ) rc->s[i] = (BYTE)i;
	for( i=0; i<256; i++ )
	{
		j = (BYTE)(j + rc->s[i] + key[i%keylen]);
		BYTE t = rc->s[i]; rc->s[i] = rc->s[j]; rc->s[j] = t;
	}
	rc->i = 0;
	rc->j = 0;
}

void SitRc4Apply( SitRc4 *rc, BYTE *buf, int len )
{
	int n;
	for( n=0; n<len; n++ )
	{
		rc->i = (BYTE)(rc->i + 1);
		rc->j = (BYTE)(rc->j + rc->s[rc->i]);
		BYTE t = rc->s[rc->i]; rc->s[rc->i] = rc->s[rc->j]; rc->s[rc->j] = t;
		BYTE k = (BYTE)(rc->s[rc->i] + rc->s[rc->j]);
		buf[n] ^= rc->s[k];
	}
}

// ---------------------------------------------------------------- RLE90
bool SitRle90Decode( const BYTE *in, DWORD inlen, DWORD *inpos,
					 BYTE *out, DWORD outlen, bool type2 )
{
	DWORD q = *inpos, o = 0;
	BYTE repeated = 0;
	DWORD count = 0;

	while( o<outlen )
	{
		BYTE b;
		if( count>0 )
		{
			out[o++] = repeated;
			count--;
			continue;
		}
		if( q>=inlen ) return false;
		b = in[q++];
		if( b!=0x90 )
		{
			repeated = b;
			out[o++] = b;
			continue;
		}
		if( q>=inlen ) return false;
		{
			BYTE n = in[q++];
			if( n==0 || (n==1 && type2) )
			{
				repeated = 0x90;
				out[o++] = 0x90;
			}
			else if( n==1 )
			{
				return false;	// plain RLE90 rejects a repeat count of 1
			}
			else
			{
				// the previous byte was already emitted once
				count = (DWORD)n - 2;
				out[o++] = repeated;
			}
		}
	}
	*inpos = q;
	return true;
}

int SitCodeNextMsb( SitCode *c, SitMsbBits *b )
{
    int node = 0, guard = 0;
    while( c->branch[0][node]!=c->branch[1][node] )
    {
        int bit = SitMsbBit(b);
        int next;
        if( b->fail || ++guard>SIT_CODE_NODES ) return -1;
        next = c->branch[bit][node];
        if( next<0 ) return -1;
        node = next;
    }
    return c->branch[0][node];
}

// ---------------------------------------------------------------- MSB bits
int SitMsbBit( SitMsbBits *b )
{
    DWORD byte;
    int bit;
    if( b->fail ) return 0;
    byte = b->bitpos >> 3;
    if( byte>=b->len ) { b->fail = true; return 0; }
    bit = (b->data[byte] >> (7 - (b->bitpos & 7))) & 1;
    b->bitpos++;
    return bit;
}

DWORD SitMsbRead( SitMsbBits *b, int n )
{
    DWORD v = 0;
    int i;
    for( i=0; i<n; i++ ) v = (v<<1) | (DWORD)SitMsbBit(b);
    return v;
}

// ---------------------------------------------------------------- prefixes
void SitCodeInit( SitCode *c )
{
    int i;
    for( i=0; i<SIT_CODE_NODES; i++ )
        { c->branch[0][i] = -1; c->branch[1][i] = -2; }
    c->n = 1;
}

bool SitCodeAdd( SitCode *c, DWORD code, int len, int value, bool lowFirst )
{
    int node = 0;
    int i;
    for( i=0; i<len; i++ )
    {
        int bit = lowFirst ? (int)((code >> i) & 1)
                           : (int)((code >> (len-1-i)) & 1);
        if( c->branch[bit][node]<0 )
        {
            if( c->n>=SIT_CODE_NODES ) return false;
            c->branch[0][c->n] = -1;
            c->branch[1][c->n] = -2;
            c->branch[bit][node] = c->n;
            c->n++;
        }
        node = c->branch[bit][node];
    }
    c->branch[0][node] = c->branch[1][node] = value;
    return true;
}

bool SitCodeFromLengths( SitCode *c, const unsigned char *lens,
                         int count, int maxlen )
{
    DWORD code = 0;
    int len, i;
    SitCodeInit( c );
    for( len=1; len<=maxlen; len++ )
    {
        for( i=0; i<count; i++ )
        {
            if( lens[i]!=len ) continue;
            if( !SitCodeAdd( c, code, len, i, false ) ) return false;
            code++;
        }
        code <<= 1;
    }
    return true;
}

int SitLsbBit( SitLsbBits *b )
{
    DWORD byte = b->bitpos >> 3;
    int bit;
    if( byte>=b->len ) { b->fail = true; return 0; }
    bit = (b->data[byte] >> (b->bitpos & 7)) & 1;
    b->bitpos++;
    return bit;
}

DWORD SitLsbRead( SitLsbBits *b, int n )
{
    DWORD v = 0;
    int i;
    for( i=0; i<n; i++ ) v |= (DWORD)SitLsbBit(b) << i;
    return v;
}

int SitCodeNext( SitCode *c, SitLsbBits *b, bool lowFirst )
{
    int node = 0, guard = 0;
    while( c->branch[0][node]!=c->branch[1][node] )
    {
        int bit = SitLsbBit(b);
        int next;
        if( b->fail || ++guard>SIT_CODE_NODES ) return -1;
        next = c->branch[bit][node];
        if( next<0 ) return -1;
        node = next;
    }
    return c->branch[0][node];
}

// ---------------------------------------------------------------- LZW
bool SitLzwDecode( const BYTE *in, DWORD inlen, DWORD *inpos,
                   BYTE *out, DWORD outlen, int maxbits )
{
    int parent[1 << 16];
    BYTE chr[1 << 16];
    DWORD bitpos = 0;
    int numsymbols, symbolsize, prevsymbol;
    DWORD symbolcounter = 0, o = 0;
    int i;
    BYTE stack[1 << 16];
    int limit = 1 << maxbits;

    for( i=0; i<limit; i++ ) { parent[i] = -1; chr[i] = (BYTE)i; }
    numsymbols = 257;               // block mode: 256 is the clear code
    symbolsize = 9;
    prevsymbol = -1;

    while( o<outlen )
    {
        DWORD symbol = 0;
        int k;
        for( k=0; k<symbolsize; k++ )
        {
            DWORD byte = bitpos >> 3;
            int bit;
            if( byte>=inlen ) { *inpos = (bitpos+7)>>3; return false; }
            bit = (in[byte] >> (bitpos & 7)) & 1;
            bitpos++;
            symbol |= (DWORD)bit << k;      // LSB first
        }
        symbolcounter++;
        if( symbol==256 )
        {
            DWORD rem = symbolcounter % 8;
            if( rem ) bitpos += (DWORD)symbolsize * (8-rem);
            numsymbols = 257;
            symbolsize = 9;
            prevsymbol = -1;
            symbolcounter = 0;
            continue;
        }
        if( prevsymbol<0 )
        {
            out[o++] = chr[symbol];
            prevsymbol = (int)symbol;
            continue;
        }
        {
            int postfix;
            int sp = prevsymbol;
            int n;
            if( symbol<(DWORD)numsymbols )
            {
                while( parent[sp]>=0 ) sp = parent[sp];
                postfix = chr[sp];
            }
            else if( symbol==(DWORD)numsymbols )
            {
                sp = prevsymbol;
                while( parent[sp]>=0 ) sp = parent[sp];
                postfix = chr[sp];
            }
            else
                { *inpos = (bitpos+7)>>3; return false; }

            if( numsymbols<(DWORD)limit )
            {
                parent[numsymbols] = prevsymbol;
                chr[numsymbols] = (BYTE)postfix;
                numsymbols++;
                if( numsymbols<(DWORD)limit && (numsymbols & (numsymbols-1))==0 )
                    symbolsize++;
            }
            // emit the string for symbol, leaf-first then reversed
            n = 0;
            sp = (int)symbol;
            while( sp>=0 && n<(int)sizeof(stack) )
            {
                stack[n++] = chr[sp];
                sp = parent[sp];
            }
            while( n>0 && o<outlen ) out[o++] = stack[--n];
            prevsymbol = (int)symbol;
        }
    }
    *inpos = (bitpos+7)>>3;
    return true;
}

// ---------------------------------------------------------------- CRC16
WORD SitCrc16( const BYTE *buf, DWORD len )
{
	WORD crc = 0;
	DWORD i;
	int k;
	for( i=0; i<len; i++ )
	{
		crc ^= buf[i];
		for( k=0; k<8; k++ )
			crc = (crc & 1) ? (WORD)((crc >> 1) ^ 0xA001) : (WORD)(crc >> 1);
	}
	return crc;
}

// ---------------------------------------------------------------- Huffman
struct SitBitCursor
{
	const BYTE *data;
	DWORD len;
	DWORD bitpos;
	bool fail;
};

static int sit_bit( SitBitCursor *c )
{
	DWORD byte = c->bitpos >> 3;
	int b;
	if( byte>=c->len ) { c->fail = true; return 0; }
	b = (c->data[byte] >> (7 - (c->bitpos & 7))) & 1;
	c->bitpos++;
	return b;
}

static DWORD sit_bits( SitBitCursor *c, int n )
{
	DWORD v = 0;
	int i;
	for( i=0; i<n; i++ ) v = (v << 1) | (DWORD)sit_bit(c);
	return v;
}

struct SitTreeNode
{
	int branch[2];
};

static bool sit_parse_tree( SitBitCursor *c, SitTreeNode *nodes,
							DWORD *used, int depth )
{
	int idx;

	if( depth>256 || c->fail ) return false;
	if( *used>=SIT_MAX_TREE_NODES ) return false;
	idx = (int)(*used);
	(*used)++;
	nodes[idx].branch[0] = -1;
	nodes[idx].branch[1] = -2;

	if( sit_bit(c) )
	{
		int value = (int)sit_bits(c, 8);
		nodes[idx].branch[0] = nodes[idx].branch[1] = value;
		return !c->fail;
	}

	// internal node: read the zero subtree into a child, then the one subtree
	{
		DWORD zeroIdx = *used;
		if( !sit_parse_tree( c, nodes, used, depth+1 ) ) return false;
		DWORD oneIdx = *used;
		if( !sit_parse_tree( c, nodes, used, depth+1 ) ) return false;
		nodes[idx].branch[0] = (int)zeroIdx;
		nodes[idx].branch[1] = (int)oneIdx;
	}
	return true;
}

bool SitHuffmanDecode( const BYTE *in, DWORD inlen, BYTE *out,
					   DWORD outlen, DWORD *consumed )
{
	SitBitCursor c;
	SitTreeNode *nodes;
	DWORD used = 0, o = 0;
	bool ok;

	if( consumed ) *consumed = 0;
	nodes = (SitTreeNode*)new BYTE[SIT_MAX_TREE_NODES * sizeof(SitTreeNode)];
	c.data = in; c.len = inlen; c.bitpos = 0; c.fail = false;
	ok = sit_parse_tree( &c, nodes, &used, 0 );

	while( ok && o<outlen )
	{
		DWORD node = 0;
		int guard = 0;
		while( nodes[node].branch[0]!=nodes[node].branch[1] )
		{
			int b = sit_bit( &c );
			int next;
			if( c.fail ) { ok = false; break; }
			next = nodes[node].branch[b];
			if( next<0 ) { ok = false; break; }
			node = (DWORD)next;
			if( ++guard>(int)used ) { ok = false; break; }
		}
		if( !ok ) break;
		out[o++] = (BYTE)nodes[node].branch[0];
	}
	delete [] (BYTE*)nodes;
	if( !ok ) return false;
	if( consumed ) *consumed = (c.bitpos + 7) >> 3;
	return true;
}
