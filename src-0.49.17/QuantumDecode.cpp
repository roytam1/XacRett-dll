// A reader for the Quantum archives of Cinematronics / Dynamix.
// See QuantumDecode.h for the format.
//
// The compressed data is an LZ77 with an adaptive binary arithmetic coder,
// the carry less ("Subbotin") variant with the 16 bit low/high/code
// registers.  The arithmetic is done in 32 bit unsigned arithmetic, and the
// cumulative counts of the models are 16 bit: the models rely on the
// truncation of the counts, so the widths must not be changed.

#include "stdafx.h"
#include "QuantumDecode.h"

#include <stdlib.h>
#include <string.h>

// The number of the padding bytes a valid archive may need at its end.
#define QUANTUM_MAXPAD	64

//==========================================================================//
// The tables
//
// The length and position tables are the same as in the Cabinet Quantum
// method and live in QuantumCore.cpp.  This format declares two more
// distance slots than the Cabinet one, both with zero extra bits, so the
// base of those two is worked out here.

static unsigned quantum_pos_base( int n )
{
	if( n < 42 ) return QtmPositionBase[n];
	// the 42nd class is the sentinel at 2 MiB (the last real class ends there)
	return QtmPositionBase[41] + (1UL << 19) + (unsigned)(n - 42);
}

static int quantum_pos_bits( int n )
{
	return (n < 42) ? (int)QtmPositionExtra[n] : 0;
}

// The number of the distance classes that are valid below a limit.
static int quantum_nclasses( unsigned limit )
{
	int n = 0;

	while( n < 43 && quantum_pos_base(n) < limit ) n++;
	return n;
}

//==========================================================================//
// The bit reader
//
// Bytes are handed to the shared fast decoder only when its bit buffer
// needs more; once the input is exhausted zero bytes are served and
// counted in overrun.

static int quantum_read_byte( void* ctx )
{
	QuantumBitIn* b = (QuantumBitIn*)ctx;

	if( b->idx >= b->len )
	{
		b->len = (int)fread( b->buf, 1, sizeof(b->buf), b->fp );
		b->idx = 0;
		if( b->len <= 0 )
		{
			b->len = 0;
			b->overrun++;		// one padding byte
			return 0;
		}
	}
	return (int)b->buf[b->idx++];
}

//==========================================================================//
// The CRC of a member
//
// It is not a CRC-32: the byte is XORed into the 16 bit register and the
// register is shifted left, the bit that falls out is fed back in.  Eight
// bytes can be combined into one rotate-by-8 and a linear combination of
// the input bytes.

static unsigned quantum_crc16_update( unsigned crc, const unsigned char* p,
									  unsigned long n )
{
	while( n >= 8 )
	{
		crc = ((crc << 8) | (crc >> 8)) & 0xFFFFu;
		crc ^= ((unsigned)p[0] << 8) ^ ((unsigned)p[1] << 7) ^
			   ((unsigned)p[2] << 6) ^ ((unsigned)p[3] << 5) ^
			   ((unsigned)p[4] << 4) ^ ((unsigned)p[5] << 3) ^
			   ((unsigned)p[6] << 2) ^ ((unsigned)p[7] << 1);
		p += 8;
		n -= 8;
	}
	while( n-- > 0 )
	{
		crc ^= *p++;
		crc = ((crc << 1) | (crc >> 15)) & 0xFFFFu;
	}
	return crc;
}

//==========================================================================//
// The window

// Copy a match into the linear window.  The history is at least winsize
// bytes behind the write position, so src is always inside the allocation.
static bool quantum_copy_match( QuantumDec* d, unsigned long dist,
								unsigned long len )
{
	unsigned char* dst;
	unsigned char* src;
	unsigned long done, n;

	if( dist == 0 || dist > d->winsize ) return false;
	if( d->winpos + len > d->winsize * 2 ) return false;
	dst = d->win + d->winpos;
	src = dst - dist;
	if( len <= 16 )
	{
		for( done=0; done<len; done++ )
			dst[done] = src[done];
	}
	else if( len <= dist )
	{
		memcpy( dst, src, (size_t)len );
	}
	else if( dist == 1 )
	{
		memset( dst, src[0], (size_t)len );
	}
	else
	{
		memcpy( dst, src, (size_t)dist );
		done = dist;
		while( done < len )
		{
			n = len - done;
			if( n > done ) n = done;
			memcpy( dst + done, dst, (size_t)n );
			done += n;
		}
	}
	d->winpos += len;
	return true;
}

//==========================================================================//
// The container

// Normalize a stored name to a relative path with backslashes: absolute
// paths, drive letters and every ".." component are dropped, so that a
// hostile member cannot escape the output directory.  Returns false when
// nothing is left.
static bool quantum_clean_name( char* dst, int dstsz, const char* src )
{
	int o = 0;
	const char* p = src;

	if( !src || !*src ) return false;
	while( *p )
	{
		const char* q = p;
		int len;
		while( *q && *q != '\\' && *q != '/' && *q != ':' ) q++;
		len = (int)(q - p);
		if( len == 0 )
		{
			// an empty component
		}
		else if( len == 1 && p[0]=='.' )
		{
			// the current directory
		}
		else if( len == 2 && p[0]=='.' && p[1]=='.' )
		{
			// a parent directory: dropped
		}
		else
		{
			if( o > 0 )
			{
				if( o >= dstsz-1 ) return false;
				dst[o++] = '\\';
			}
			if( o + len > dstsz-1 ) len = dstsz-1-o;
			if( len <= 0 ) return false;
			memcpy( dst+o, p, len );
			o += len;
		}
		p = q;
		while( *p=='\\' || *p=='/' || *p==':' ) p++;
	}
	if( o <= 0 ) return false;
	dst[o] = '\0';
	return true;
}

// Read one byte of the file; -1 at the end of it.
static int quantum_fgetc( FILE* fp )
{
	int c = fgetc( fp );

	if( c == EOF ) return -1;
	return c & 0xFF;
}

// Read a length prefixed string.  Returns false at the end of the file.
static bool quantum_read_string( FILE* fp, char* dst, int dstsz )
{
	int n, i, c;

	n = quantum_fgetc( fp );
	if( n < 0 ) return false;
	if( n >= 0x80 )
	{
		int n2 = quantum_fgetc( fp );
		if( n2 < 0 ) return false;
		n = ((n & 0x7F) << 8) | n2;
	}
	if( n > dstsz-1 ) return false;
	for( i=0; i<n; i++ )
	{
		c = quantum_fgetc( fp );
		if( c < 0 ) return false;
		dst[i] = (char)c;
	}
	dst[n] = '\0';
	return true;
}

bool QuantumOpen( const char* fname, QuantumArchive* arc )
{
	FILE* fp;
	unsigned char hdr[8];
	unsigned long fsize;
	int i;
	int nfiles;
	int windowbits;
	int level;

	memset( arc, 0, sizeof(*arc) );

	fp = fopen( fname, "rb" );
	if( !fp ) return false;
	fseek( fp, 0, SEEK_END );
	fsize = (unsigned long)ftell( fp );
	fseek( fp, 0, SEEK_SET );

	if( fsize < 8 ) { fclose(fp); return false; }
	if( fread( hdr, 1, 8, fp ) != 8 ) { fclose(fp); return false; }
	if( hdr[0] != 'D' || hdr[1] != 'S' ) { fclose(fp); return false; }

	nfiles     = (int)hdr[4] | ((int)hdr[5] << 8);
	windowbits = (int)hdr[6];
	level      = (int)hdr[7] & 7;
	if( nfiles <= 0 || nfiles > QUANTUM_MAX_FILES ) { fclose(fp); return false; }
	if( windowbits < 10 || windowbits > 21 ) { fclose(fp); return false; }

	arc->files = (QuantumFile*)calloc( nfiles, sizeof(QuantumFile) );
	if( !arc->files ) { fclose(fp); return false; }

	for( i=0; i<nfiles; i++ )
	{
		unsigned long size, tm, dt;

		if( !quantum_read_string( fp, arc->files[i].name, QUANTUM_MAX_NAME ) )
			goto fail;
		if( !quantum_read_string( fp, arc->files[i].comment, QUANTUM_MAX_NAME ) )
			goto fail;
		if( fread( hdr, 1, 8, fp ) != 8 ) goto fail;
		size = (unsigned long)hdr[0] | ((unsigned long)hdr[1]<<8) |
			   ((unsigned long)hdr[2]<<16) | ((unsigned long)hdr[3]<<24);
		tm = (unsigned long)hdr[4] | ((unsigned long)hdr[5]<<8);
		dt = (unsigned long)hdr[6] | ((unsigned long)hdr[7]<<8);
		arc->files[i].size = (DWORD)size;
		arc->files[i].time = (WORD)tm;
		arc->files[i].date = (WORD)dt;
		// the stored name is turned into a relative path here, so that
		// the listing and the extraction cannot disagree about it
		{
			char raw[QUANTUM_MAX_NAME];
			lstrcpyn( raw, arc->files[i].name, (int)sizeof(raw) );
			if( !quantum_clean_name( arc->files[i].name, QUANTUM_MAX_NAME, raw ) )
			{
				arc->files[i].name[0] = '\0';
				arc->files[i].badname = 1;
			}
		}
	}

	arc->nfile		= nfiles;
	arc->level		= level;
	arc->windowbits	= windowbits;
	arc->window		= 1UL << windowbits;
	arc->dataoff	= (unsigned long)ftell( fp );
	arc->nextmember	= 0;

	// the decoder
	arc->dec = (QuantumDec*)malloc( sizeof(QuantumDec) );
	if( !arc->dec ) goto fail;
	memset( arc->dec, 0, sizeof(QuantumDec) );

	arc->dec->in.fp = fp;
	arc->dec->in.len = 0;
	arc->dec->in.idx = 0;
	arc->dec->in.bits.bitbuf = 0;
	arc->dec->in.bits.nbits = 0;
	arc->dec->in.overrun = 0;
	arc->dec->winsize = arc->window;
	arc->dec->winpos = arc->window;
	arc->dec->win = (unsigned char*)malloc( arc->window * 2 );
	if( !arc->dec->win ) goto fail;
	memset( arc->dec->win, 0, arc->window * 2 );

	QtmInitModel( &arc->dec->token, arc->dec->tokenSyms, 0, 7, 7 );
	for( i=0; i<4; i++ )
		QtmInitModel( &arc->dec->literal[i], arc->dec->litSyms[i], 64*i, 64, 64 );
	QtmInitModel( &arc->dec->ctx, arc->dec->ctxSyms, 0, 27, 27 );
	{
		int nf = quantum_nclasses((unsigned)arc->window);
		int n4 = quantum_nclasses((unsigned)((arc->window < 0x1000UL) ? arc->window : 0x1000UL));
		int n256 = quantum_nclasses((unsigned)((arc->window < 0x40000UL) ? arc->window : 0x40000UL));
		QtmInitModel( &arc->dec->dist_full, arc->dec->distSyms[0], 0, nf, nf );
		QtmInitModel( &arc->dec->dist_4k, arc->dec->distSyms[1], 0, n4, n4 );
		QtmInitModel( &arc->dec->dist_256k, arc->dec->distSyms[2], 0, n256, n256 );
	}

	// the coder is initialised once for the whole archive
	if( fseek( fp, (long)arc->dataoff, SEEK_SET ) != 0 )
		goto fail;
	if( !QtmArithInitFast( &arc->dec->arith, &arc->dec->in.bits,
						   quantum_read_byte, &arc->dec->in ) )
		goto fail;

	return true;

fail:
	{
		bool had_dec = (arc->dec != NULL);
		QuantumClose( arc );
		if( !had_dec ) fclose( fp );
	}
	return false;
}

void QuantumClose( QuantumArchive* arc )
{
	if( !arc ) return;
	if( arc->dec )
	{
		if( arc->dec->in.fp ) fclose( arc->dec->in.fp );
		if( arc->dec->win ) free( arc->dec->win );
		free( arc->dec );
		arc->dec = NULL;
	}
	if( arc->files ) { free( arc->files ); arc->files = NULL; }
	arc->nfile = 0;
}

bool QuantumDecodeMember( QuantumArchive* arc, int index, const char* outpath )
{
	QuantumDec* d;
	QuantumFile* f;
	FILE* out = NULL;
	unsigned long remaining;
	unsigned long produced = 0;
	unsigned long outmark;
	unsigned crc = 0;
	unsigned stored = 0;
	unsigned long stored16 = 0;
	bool ok = true;

	if( !arc || !arc->dec ) return false;
	if( index < 0 || index >= arc->nfile ) return false;
	if( index != arc->nextmember ) return false;	// the order matters

	d = arc->dec;
	f = &arc->files[index];
	remaining = f->size;

	if( outpath )
	{
		out = fopen( outpath, "wb" );
		if( !out ) return false;
	}

	outmark = d->winpos;

	while( remaining > 0 )
	{
		int tok, sym;
		unsigned long raw, len, dist;

		if( d->in.overrun > QUANTUM_MAXPAD )
		{
			// the compressed stream is exhausted: the archive is
			// truncated or corrupt
			ok = false;
			break;
		}
		if( d->winpos >= d->winsize * 2 - 300 )
		{
			// flush the pending output of this member, then slide the
			// linear window back to its initial position
			if( d->winpos > outmark )
			{
				unsigned long n = d->winpos - outmark;
				crc = quantum_crc16_update( crc, d->win + outmark, n );
				if( out && fwrite( d->win + outmark, 1, (size_t)n, out ) != n )
				{
					ok = false;
					break;
				}
				outmark = d->winpos;
			}
			memmove( d->win, d->win + d->winpos - d->winsize,
					 (size_t)d->winsize );
			d->winpos = d->winsize;
			outmark = d->winpos;
		}

		if( !QtmDecodeSymbolFast( &d->token, &d->arith, &d->in.bits,
								  quantum_read_byte, &d->in, &tok ) )
		{
			ok = false;
			break;
		}
		if( tok < 4 )
		{
			// a literal: the token is the group of the byte
			unsigned char b;
			if( !QtmDecodeSymbolFast( &d->literal[tok], &d->arith,
									  &d->in.bits, quantum_read_byte,
									  &d->in, &sym ) )
			{
				ok = false;
				break;
			}
			b = (unsigned char)sym;
			d->win[d->winpos++] = b;
			produced++;
			remaining--;
		}
		else if( tok == 4 || tok == 5 )
		{
			// a match of 3 or 4 bytes, its distance is coded with the
			// model of the distances below 4 K or 256 K
			if( tok == 4 )
			{
				if( !QtmDecodeSymbolFast( &d->dist_4k, &d->arith,
										  &d->in.bits, quantum_read_byte,
										  &d->in, &sym ) )
				{
					ok = false;
					break;
				}
				len = 3;
			}
			else
			{
				if( !QtmDecodeSymbolFast( &d->dist_256k, &d->arith,
										  &d->in.bits, quantum_read_byte,
										  &d->in, &sym ) )
				{
					ok = false;
					break;
				}
				len = 4;
			}
			if( !QtmReadBitsFast( &d->in.bits, quantum_read_byte, &d->in,
								  quantum_pos_bits( sym ), &raw ) )
			{
				ok = false;
				break;
			}
			dist = quantum_pos_base( sym ) + raw + 1;
			if( len > remaining ) { ok = false; break; }
			if( !quantum_copy_match( d, dist, len ) ) { ok = false; break; }
			produced += len;
			remaining -= len;
		}
		else
		{
			// a match of 5 to 259 bytes
			int ctxcls;
			if( !QtmDecodeSymbolFast( &d->ctx, &d->arith, &d->in.bits,
									  quantum_read_byte, &d->in, &ctxcls ) )
			{
				ok = false;
				break;
			}
			// the raw length bits come out before the distance symbol
			if( !QtmReadBitsFast( &d->in.bits, quantum_read_byte, &d->in,
								  QtmLengthExtra[ctxcls], &raw ) )
			{
				ok = false;
				break;
			}
			len = QtmLengthBase[ctxcls] + raw + 5;
			if( !QtmDecodeSymbolFast( &d->dist_full, &d->arith, &d->in.bits,
									  quantum_read_byte, &d->in, &sym ) )
			{
				ok = false;
				break;
			}
			if( !QtmReadBitsFast( &d->in.bits, quantum_read_byte, &d->in,
								  quantum_pos_bits( sym ), &raw ) )
			{
				ok = false;
				break;
			}
			dist = quantum_pos_base( sym ) + raw + 1;
			if( len > remaining ) { ok = false; break; }
			if( !quantum_copy_match( d, dist, len ) ) { ok = false; break; }
			produced += len;
			remaining -= len;
		}
		if( remaining > f->size )
		{
			// the member is corrupt
			ok = false;
			break;
		}
	}

	// flush the rest of the output
	if( ok && d->winpos > outmark )
	{
		unsigned long n = d->winpos - outmark;
		crc = quantum_crc16_update( crc, d->win + outmark, n );
		if( out && fwrite( d->win + outmark, 1, (size_t)n, out ) != n )
			ok = false;
	}

	if( !QtmReadBitsFast( &d->in.bits, quantum_read_byte, &d->in, 16, &stored16 ) )
		ok = false;
	stored = (unsigned)stored16;
	if( out )
	{
		if( fclose( out ) != 0 ) ok = false;
	}
	arc->nextmember = index + 1;

	if( !ok ) return false;
	if( produced != f->size ) return false;
	if( stored != crc ) return false;
	return true;
}
