// A reader for BlakHole (.bh) archives.  See BlakHoleDecode.h for the
// format.  The compression is the raw DEFLATE already in the zlib subset
// and the encryption is the same traditional PKZIP stream cipher the
// ZIP/ALZ/EGG providers use (ZipCrypto).

#include "stdafx.h"
#include "BlakHoleDecode.h"
#include "ZipCrypto.h"
#include "zlib/zlib.h"

#include <stdlib.h>
#include <string.h>

#define BH_MAX_MEMBERS	100000

static WORD bhGet16( const unsigned char* p )
{
	return (WORD)( (WORD)p[0] | ((WORD)p[1] << 8) );
}

static DWORD bhGet32( const unsigned char* p )
{
	return (DWORD)p[0] | ((DWORD)p[1] << 8) |
	       ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

static bool bhMagic( const unsigned char* p )
{
	return p[0] == 0x42 && p[1] == 0x48 && p[2] == 0x05 && p[3] == 0x07;
}

// Structural checks of a 37-byte header at `h`.  `remaining` is how many
// bytes are left in the file from the header start.
static bool bhStructOk( const unsigned char* h, unsigned long remaining,
                        WORD* pnamelen, DWORD* pcsize )
{
	WORD namelen;
	DWORD csize;

	if( remaining < BH_HEADER_SIZE )
		return false;
	if( !bhMagic( h ) )
		return false;
	if( bhGet16( h + 6 ) != BH_HEADER_SIZE )
		return false;
	namelen = bhGet16( h + 33 );
	if( namelen == 0 || namelen >= MAX_PATH )
		return false;
	if( bhGet16( h + 4 ) != (WORD)( BH_HEADER_SIZE + namelen ) )
		return false;
	if( remaining - BH_HEADER_SIZE < namelen )
		return false;
	csize = bhGet32( h + 15 );
	if( remaining - BH_HEADER_SIZE - namelen < csize )
		return false;
	if( ( h[9] & BH_FLAG_ENCRYPTED ) && csize < 12 )
		return false;

	if( pnamelen ) *pnamelen = namelen;
	if( pcsize ) *pcsize = csize;
	return true;
}

// Structural check plus the printable-name check, for a caller that has
// the header AND the name bytes in its buffer.
static bool bhHeaderOk( const unsigned char* h, unsigned long avail,
                        unsigned long remaining, WORD* pnamelen,
                        DWORD* pcsize )
{
	WORD namelen;
	DWORD csize;
	unsigned long i;

	if( avail < BH_HEADER_SIZE )
		return false;
	if( !bhStructOk( h, remaining, &namelen, &csize ) )
		return false;
	if( avail < (unsigned long)BH_HEADER_SIZE + namelen )
		return false;
	for( i = 0; i < namelen; i++ )
		if( h[BH_HEADER_SIZE + i] < 0x20 )
			return false;

	if( pnamelen ) *pnamelen = namelen;
	if( pcsize ) *pcsize = csize;
	return true;
}

bool BhCheckBuffer( const unsigned char* buf, unsigned long siz,
                    unsigned long fsize, unsigned long* offset )
{
	unsigned long i;

	if( !buf || siz < 4 || fsize < BH_HEADER_SIZE )
		return false;

	// Find the first magic.  The reference extractor scans the file for
	// it, so archives embedded after a stub are found as well.
	for( i = 0; i + 4 <= siz; i++ )
	{
		if( buf[i] == 0x42 && buf[i+1] == 0x48 &&
		    buf[i+2] == 0x05 && buf[i+3] == 0x07 )
		{
			if( siz - i < BH_HEADER_SIZE )
				return false;
			// Only the documented methods are claimed.  An entry with a
			// different method would be listed by the generic walker but
			// could never be decoded here.
			if( buf[i+10] != BH_METHOD_STORE &&
			    buf[i+10] != BH_METHOD_DEFLATE )
				return false;
			if( !bhHeaderOk( buf + i, siz - i, fsize - i, NULL, NULL ) )
				return false;
			if( offset ) *offset = i;
			return true;
		}
	}
	return false;
}

// Locate the first magic in the file without loading the whole thing.
static bool bhFindMagic( FILE* fp, unsigned long fsize, unsigned long* start )
{
	unsigned char buf[4096];
	unsigned long base = 0;
	unsigned long len = 0;

	if( fsize < 4 )
		return false;
	if( fseek( fp, 0, SEEK_SET ) != 0 )
		return false;

	for( ;; )
	{
		size_t want, got;
		unsigned long i;

		want = sizeof(buf) - (size_t)len;
		if( (unsigned long)want > fsize - ( base + len ) )
			want = (size_t)( fsize - ( base + len ) );
		if( want == 0 )
			break;
		got = fread( buf + len, 1, want, fp );
		if( got == 0 )
			break;
		len += (unsigned long)got;

		for( i = 0; i + 4 <= len; i++ )
		{
			if( bhMagic( buf + i ) )
			{
				*start = base + i;
				return true;
			}
		}

		if( len < 3 )
			break;
		memmove( buf, buf + len - 3, 3 );
		base += len - 3;
		len = 3;
	}
	return false;
}

bool BhOpen( const char* fname, BhArchive* arc )
{
	FILE* fp;
	long fsz;
	unsigned long fsize;
	unsigned long start;
	unsigned long pos;
	BhMember* files = NULL;
	int nfile = 0, cap = 0;
	unsigned char hdr[BH_HEADER_SIZE];
	char name[MAX_PATH + 1];

	memset( arc, 0, sizeof(*arc) );

	fp = fopen( fname, "rb" );
	if( !fp )
		return false;
	if( fseek( fp, 0, SEEK_END ) != 0 )
	{
		fclose( fp );
		return false;
	}
	fsz = ftell( fp );
	if( fsz < 0 )
	{
		fclose( fp );
		return false;
	}
	fsize = (unsigned long)fsz;
	if( !bhFindMagic( fp, fsize, &start ) )
	{
		fclose( fp );
		return false;
	}

	pos = start;
	for( ;; )
	{
		WORD namelen;
		DWORD csize;
		unsigned long dataoff;
		BhMember m;
		int i;

		if( pos == fsize )
			break;
		if( pos > fsize )
			goto fail;
		if( fsize - pos < BH_HEADER_SIZE )
			goto fail;

		if( fseek( fp, (long)pos, SEEK_SET ) != 0 )
			goto fail;
		if( fread( hdr, 1, BH_HEADER_SIZE, fp ) != BH_HEADER_SIZE )
			goto fail;

		// The reference stops at the first non-magic record; anything
		// that looks like a truncated next record was rejected above.
		if( !bhMagic( hdr ) )
			break;

		if( !bhStructOk( hdr, fsize - pos, &namelen, &csize ) )
			goto fail;

		dataoff = pos + BH_HEADER_SIZE + namelen;
		if( fread( name, 1, namelen, fp ) != namelen )
			goto fail;
		name[namelen] = '\0';

		if( nfile >= BH_MAX_MEMBERS )
			goto fail;
		if( nfile == cap )
		{
			int ncap = cap ? cap * 2 : 16;
			BhMember* nf;
			if( ncap > BH_MAX_MEMBERS )
				ncap = BH_MAX_MEMBERS;
			nf = (BhMember*)realloc( files, (size_t)ncap * sizeof(BhMember) );
			if( !nf )
				goto fail;
			files = nf;
			cap = ncap;
		}

		memset( &m, 0, sizeof(m) );
		for( i = 0; i < (int)namelen; i++ )
			m.path[i] = name[i] == '/' ? '\\' : name[i];
		m.path[namelen] = '\0';
		m.dataoff = dataoff;
		m.csize = csize;
		m.payload = csize - ( ( hdr[9] & BH_FLAG_ENCRYPTED ) ? 12 : 0 );
		m.orig = bhGet32( hdr + 19 );
		m.crc = bhGet32( hdr + 23 );
		m.dtime = bhGet16( hdr + 11 );
		m.ddate = bhGet16( hdr + 13 );
		m.attr = bhGet16( hdr + 27 );
		m.flags = hdr[9];
		m.method = hdr[10];
		m.encrypted = ( hdr[9] & BH_FLAG_ENCRYPTED ) ? 1 : 0;
		files[nfile++] = m;

		pos = dataoff + csize;
	}

	if( nfile == 0 )
		goto fail;

	arc->fp = fp;
	arc->files = files;
	arc->nfile = nfile;
	return true;

fail:
	if( files ) free( files );
	fclose( fp );
	return false;
}

void BhClose( BhArchive* arc )
{
	if( arc->fp ) { fclose( arc->fp ); arc->fp = NULL; }
	if( arc->files ) { free( arc->files ); arc->files = NULL; }
	arc->nfile = 0;
}

// Raw DEFLATE into `dst`, which has room for `dlen` bytes plus one extra
// byte so a stream that expands beyond dlen is detected without a second
// buffer.  The stream must end normally and produce exactly dlen bytes.
static bool bhInflate( const unsigned char* src, DWORD slen,
                       unsigned char* dst, DWORD dlen )
{
	z_stream_s zs;
	int err;
	bool ok = false;

	if( slen == 0 )
		return dlen == 0;

	memset( &zs, 0, sizeof(zs) );
	zs.next_in = (Bytef*)src;
	zs.avail_in = (uInt)slen;
	zs.next_out = (Bytef*)dst;
	zs.avail_out = (uInt)( dlen + 1 );
	if( inflateInit2( &zs, -15 ) != Z_OK )
		return false;

	for( ;; )
	{
		uInt in0 = zs.avail_in;
		uInt out0 = zs.avail_out;
		err = inflate( &zs, Z_NO_FLUSH );
		if( err == Z_STREAM_END )
		{
			ok = ( zs.total_out == dlen );
			break;
		}
		if( err != Z_OK )
			break;
		if( zs.avail_out == 0 )
			break; // produced more than dlen bytes
		if( zs.avail_in == in0 && zs.avail_out == out0 )
			break; // no progress: truncated or malformed stream
	}
	inflateEnd( &zs );
	return ok;
}

bool BhExtract( BhArchive* arc, int index, const char* outpath,
                const char* password )
{
	BhMember* f;
	unsigned char* comp = NULL;
	unsigned char* out = NULL;
	DWORD outcap;
	bool ok = false;
	FILE* of;

	if( !arc || !arc->fp )
		return false;
	if( index < 0 || index >= arc->nfile )
		return false;
	f = &arc->files[index];

	if( f->orig > BH_MAX_MEMBER )
		return false;
	if( f->method != BH_METHOD_STORE && f->method != BH_METHOD_DEFLATE )
		return false;
	if( f->encrypted && ( !password || !*password ) )
		return false;
	if( f->payload > BH_MAX_MEMBER )
		return false;

	comp = (unsigned char*)malloc( ( f->payload ? f->payload : 1 ) );
	if( !comp )
		return false;

	if( fseek( arc->fp, (long)f->dataoff, SEEK_SET ) != 0 )
	{
		free( comp );
		return false;
	}

	if( f->encrypted )
	{
		unsigned char eh[12];
		unsigned char expect;
		ZipCrypto zc;

		if( fread( eh, 1, 12, arc->fp ) != 12 )
		{
			free( comp );
			return false;
		}
		zc.Init( password );
		zc.DecodeBuffer( eh, 12 );
		if( f->flags & BH_FLAG_EXTRA_CHECK )
			expect = (unsigned char)( ( f->ddate >> 8 ) & 0xFF );
		else
			expect = (unsigned char)( ( f->crc >> 24 ) & 0xFF );
		if( eh[11] != expect )
		{
			free( comp );
			return false;
		}
		if( f->payload && fread( comp, 1, f->payload, arc->fp ) != f->payload )
		{
			free( comp );
			return false;
		}
		if( f->payload )
			zc.DecodeBuffer( comp, (int)f->payload );
	}
	else
	{
		if( f->payload && fread( comp, 1, f->payload, arc->fp ) != f->payload )
		{
			free( comp );
			return false;
		}
	}

	outcap = f->orig + 1;
	out = (unsigned char*)malloc( outcap );
	if( !out )
	{
		free( comp );
		return false;
	}

	if( f->method == BH_METHOD_STORE )
	{
		if( f->payload >= f->orig )
		{
			if( f->orig )
				memcpy( out, comp, f->orig );
			ok = true;
		}
	}
	else
	{
		if( f->payload == 0 )
			ok = ( f->orig == 0 );
		else
			ok = bhInflate( comp, f->payload, out, f->orig );
	}

	if( ok )
	{
		DWORD crc = ZipCrypto::Crc( 0, out, (int)f->orig );
		if( crc != f->crc )
			ok = false;
	}

	if( ok )
	{
		of = fopen( outpath, "wb" );
		if( !of )
			ok = false;
		else
		{
			if( f->orig && fwrite( out, 1, f->orig, of ) != f->orig )
				ok = false;
			if( fclose( of ) != 0 )
				ok = false;
		}
	}

	free( out );
	free( comp );
	return ok;
}
