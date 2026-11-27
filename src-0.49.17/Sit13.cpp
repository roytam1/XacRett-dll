// StuffIt classic method 13 (LZ + Huffman).  Clean-room C implementation
// from the format description in the LGPL-3.0 newtua-stuffit reference.
// Tables are data-only (Sit13Tables.h).

#include "stdafx.h"
#include "StuffItCodec.h"
#include "Sit13Tables.h"

#define SIT13_WINDOW 65536
#define SIT13_SYMS 321

static bool sit13_parse_code( SitLsbBits *bits, SitCode *meta,
							  int numcodes, SitCode *out )
{
	int lengths[SIT13_SYMS];
	int length = 0, i = 0;
	int setcount = 0;
	unsigned char lens[SIT13_SYMS];

	for( i=0; i<SIT13_SYMS; i++ ) lengths[i] = 0;
	i = 0;
	while( i<numcodes )
	{
		int val = SitCodeNext( meta, bits, true );
		if( val<0 || bits->fail ) return false;
		switch( val )
		{
		case 31: length = -1; break;
		case 32: length++; break;
		case 33: length--; break;
		case 34:
			if( SitLsbBit(bits) )
			{
				if( i>=numcodes ) return false;
				lengths[i++] = length;
				setcount++;
			}
			break;
		case 35:
		case 36:
			{
				int n = (int)SitLsbRead( bits, val==35 ? 3 : 6 ) +
						(val==35 ? 2 : 10);
				while( n-- > 0 )
				{
					if( i>=numcodes ) return false;
					lengths[i++] = length;
					setcount++;
				}
			}
			break;
		default:
			length = val + 1;
			break;
		}
		if( i>=numcodes ) return false;
		lengths[i++] = length;
		setcount++;
		if( setcount>numcodes*2 ) return false;
	}
	for( i=0; i<numcodes; i++ )
		lens[i] = (unsigned char)(lengths[i]>0 ? lengths[i] : 0);
	return SitCodeFromLengths( out, lens, numcodes, 32 );
}

bool Sit13Decode( const BYTE *src, DWORD srclen, BYTE *out, DWORD outlen )
{
	SitLsbBits bits;
	SitCode meta, first, second, offset;
	BYTE *window;
	DWORD winpos = 0, o = 0;
	bool nextSecond = false;
	int val;
	unsigned char sel;

	if( outlen==0 ) return true;
	bits.data = src; bits.len = srclen; bits.bitpos = 0; bits.fail = false;

	sel = (unsigned char)SitLsbRead( &bits, 8 );
	if( bits.fail ) return false;
	if( (sel>>4)==0 )
	{
		int i;
		SitCodeInit( &meta );
		for( i=0; i<37; i++ )
			if( !SitCodeAdd( &meta, META_CODES[i], META_CODE_LENGTHS[i], i, true ) )
				return false;
		if( !sit13_parse_code( &bits, &meta, SIT13_SYMS, &first ) ) return false;
		if( sel & 0x08 )
			second = first;
		else if( !sit13_parse_code( &bits, &meta, SIT13_SYMS, &second ) )
			return false;
		if( !sit13_parse_code( &bits, &meta, (sel & 7)+10, &offset ) )
			return false;
	}
	else if( (sel>>4)<=5 )
	{
		int t = (sel>>4)-1;
		const unsigned char *f = NULL, *sec = NULL, *off = NULL;
		int offn = 0;
		switch( t )
		{
		case 0: f=FIRST_CODE_LENGTHS_1; sec=SECOND_CODE_LENGTHS_1; off=OFFSET_CODE_LENGTHS_1; offn=11; break;
		case 1: f=FIRST_CODE_LENGTHS_2; sec=SECOND_CODE_LENGTHS_2; off=OFFSET_CODE_LENGTHS_2; offn=13; break;
		case 2: f=FIRST_CODE_LENGTHS_3; sec=SECOND_CODE_LENGTHS_3; off=OFFSET_CODE_LENGTHS_3; offn=14; break;
		case 3: f=FIRST_CODE_LENGTHS_4; sec=SECOND_CODE_LENGTHS_4; off=OFFSET_CODE_LENGTHS_4; offn=11; break;
		case 4: f=FIRST_CODE_LENGTHS_5; sec=SECOND_CODE_LENGTHS_5; off=OFFSET_CODE_LENGTHS_5; offn=11; break;
		default: return false;
		}
		if( !SitCodeFromLengths( &first, f, SIT13_SYMS, 32 ) ||
			!SitCodeFromLengths( &second, sec, SIT13_SYMS, 32 ) ||
			!SitCodeFromLengths( &offset, off, offn, 32 ) )
			return false;
	}
	else
		return false;

	window = (BYTE*)new BYTE[SIT13_WINDOW];
	memset( window, 0, SIT13_WINDOW );

	while( o<outlen && !bits.fail )
	{
		DWORD length, dist, remaining;
		SitCode *code = nextSecond ? &second : &first;
		val = SitCodeNext( code, &bits, true );
		if( val<0 || bits.fail ) { delete [] window; return false; }
		if( val<0x100 )
		{
			BYTE b = (BYTE)val;
			window[winpos & (SIT13_WINDOW-1)] = b;
			winpos++;
			out[o++] = b;
			nextSecond = false;
			continue;
		}
		nextSecond = true;
		if( val<0x13e ) length = (DWORD)(val-0x100+3);
		else if( val==0x13e ) length = SitLsbRead(&bits,10)+65;
		else if( val==0x13f ) length = SitLsbRead(&bits,15)+65;
		else { delete [] window; return false; }

		val = SitCodeNext( &offset, &bits, true );
		if( val<0 ) { delete [] window; return false; }
		if( val==0 ) dist = 1;
		else if( val==1 ) dist = 2;
		else dist = (1UL << (val-1)) + SitLsbRead(&bits,val-1) + 1;
		if( bits.fail ) { delete [] window; return false; }

		remaining = outlen-o;
		if( length>remaining ) length = remaining;
		while( length-- > 0 )
		{
			BYTE b = window[(winpos-dist) & (SIT13_WINDOW-1)];
			window[winpos & (SIT13_WINDOW-1)] = b;
			winpos++;
			out[o++] = b;
		}
	}
	delete [] window;
	return o==outlen && !bits.fail;
}
