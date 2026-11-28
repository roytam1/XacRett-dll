// Classic StuffIt container.  See StuffIt.h.

#include "stdafx.h"
#include "StuffIt.h"

#define SIT_ENTRY_SIZE		112
#define SIT_START_FOLDER	0x20
#define SIT_END_FOLDER		0x21
#define SIT_FOLDER_MASK		0x6F	// !(0x80 | 0x10)
#define SIT_MAX_DEPTH		64

static DWORD sit_be32( const BYTE *p )
{
	return ((DWORD)p[0] << 24) | ((DWORD)p[1] << 16) |
		   ((DWORD)p[2] << 8) | (DWORD)p[3];
}
static WORD sit_be16( const BYTE *p )
{
	return (WORD)(((WORD)p[0] << 8) | p[1]);
}

static bool sit_add_entry( SitArchive *arc, const char *name, BYTE method,
						   bool resource, DWORD len, DWORD complen,
						   DWORD off, WORD crc, WORD date )
{
	SitEntry *e;
	if( arc->n>=SIT_MAX_ENTRIES ) return false;
	e = &arc->entries[arc->n++];
	lstrcpyn( e->name, name, MAX_PATH );
	e->method = method;
	e->resource = resource;
	e->isdir = false;
	e->length = len;
	e->complen = complen;
	e->offset = off;
	e->crc = crc;
	e->date = date;
	return true;
}

bool SitOpen( const char *fname, SitArchive *arc )
{
	FILE *fp;
	long fsize;
	DWORD totalsize, pos;
	char dirs[SIT_MAX_DEPTH][MAX_PATH];
	int depth = 0;
	bool ok = false;

	memset( arc, 0, sizeof(*arc) );
	fp = fopen( fname, "rb" );
	if( !fp ) return false;
	fseek( fp, 0, SEEK_END );
	fsize = ftell( fp );
	fseek( fp, 0, SEEK_SET );
	if( fsize < SIT_HEADER_SIZE+SIT_ENTRY_SIZE ) { fclose(fp); return false; }

	arc->img = (BYTE*)new BYTE[fsize];
	if( fread( arc->img, 1, fsize, fp ) != (size_t)fsize )
		{ fclose(fp); delete [] arc->img; arc->img = NULL; return false; }
	fclose( fp );
	arc->len = (DWORD)fsize;
	arc->entries = (SitEntry*)new BYTE[SIT_MAX_ENTRIES * sizeof(SitEntry)];
	memset( arc->entries, 0, SIT_MAX_ENTRIES * sizeof(SitEntry) );

	if( memcmp( arc->img, "SIT!", 4 )!=0 ||
		memcmp( arc->img+10, "rLau", 4 )!=0 )
		goto fail;
	totalsize = sit_be32( arc->img+6 );
	if( totalsize<arc->len ) { /* bound the record loop */ }
	else totalsize = arc->len;

	pos = SIT_HEADER_SIZE;
	while( pos+SIT_ENTRY_SIZE<=totalsize && pos+SIT_ENTRY_SIZE<=arc->len )
	{
		const BYTE *h = arc->img + pos;
		BYTE rm = h[0], dm = h[1];
		BYTE nl = h[2];
		char name[MAX_PATH];
		DWORD rlen, dlen, rcomp, dcomp;
		WORD crc;
		int n = nl < 31 ? nl : 31;

		if( SitCrc16( h, SIT_ENTRY_SIZE-2 )!=sit_be16(h+SIT_ENTRY_SIZE-2) )
			goto fail;
		memcpy( name, h+3, n );
		name[n] = 0;

		if( (rm & SIT_FOLDER_MASK)==SIT_START_FOLDER ||
			(dm & SIT_FOLDER_MASK)==SIT_START_FOLDER )
		{
			if( depth>=SIT_MAX_DEPTH ) goto fail;
			lstrcpyn( dirs[depth++], name, MAX_PATH );
			pos += SIT_ENTRY_SIZE;
			continue;
		}
		if( (rm & SIT_FOLDER_MASK)==SIT_END_FOLDER ||
			(dm & SIT_FOLDER_MASK)==SIT_END_FOLDER )
		{
			if( depth>0 ) depth--;
			pos += SIT_ENTRY_SIZE;
			continue;
		}

		rlen = sit_be32( h+84 );
		dlen = sit_be32( h+88 );
		rcomp = sit_be32( h+92 );
		dcomp = sit_be32( h+96 );
		crc = sit_be16( h+100 );

		if( rcomp+dcomp > arc->len-pos-SIT_ENTRY_SIZE ) goto fail;
		{
			char full[MAX_PATH];
			if( depth>0 )
				wsprintf( full, "%s/%s", dirs[depth-1], name );
			else
				lstrcpyn( full, name, MAX_PATH );

			if( rlen!=0 )
			{
				if( !sit_add_entry( arc, full, rm, true, rlen, rcomp,
									pos+SIT_ENTRY_SIZE, sit_be16(h+100),
									sit_be16(h+76) ) )
					goto fail;
			}
			if( dlen!=0 || rlen==0 )
			{
				if( !sit_add_entry( arc, full, dm, false, dlen, dcomp,
									pos+SIT_ENTRY_SIZE+rcomp, sit_be16(h+102),
									sit_be16(h+76) ) )
					goto fail;
			}
		}
		pos += SIT_ENTRY_SIZE + rcomp + dcomp;
	}
	ok = true;
fail:
	if( !ok ) { delete [] (BYTE*)arc->entries; arc->entries = NULL; arc->n = 0; }
	return ok;
}

void SitClose( SitArchive *arc )
{
	if( !arc ) return;
	if( arc->entries ) { delete [] (BYTE*)arc->entries; arc->entries = NULL; }
	if( arc->img ) { delete [] arc->img; arc->img = NULL; }
	arc->n = 0;
}

bool SitDecodeFork( SitArchive *arc, const SitEntry *e, BYTE *out )
{
	const BYTE *raw;
	DWORD consumed = 0;
	bool ok = false;
	BYTE method = e->method & 0x0F;

	if( e->offset+e->complen > arc->len ) return false;
	raw = arc->img + e->offset;
	if( e->length==0 ) return true;

	switch( method )
	{
	case 0:
		if( e->complen < e->length ) return false;
		memcpy( out, raw, e->length );
		ok = true;
		break;
	case 1:
		ok = SitRle90Decode( raw, e->complen, &consumed,
							 out, e->length, false );
		break;
	case 2:
		ok = SitLzwDecode( raw, e->complen, &consumed, out, e->length, 14 );
		break;
	case 3:
		ok = SitHuffmanDecode( raw, e->complen, out, e->length, &consumed );
		break;
	case 13:
		ok = Sit13Decode( raw, e->complen, out, e->length );
		break;
	case 15:
		ok = Sit15Decode( raw, e->complen, out, e->length );
		break;
	case 5:
		ok = Sit5MethodDecode( raw, e->complen, out, e->length );
		break;
	default:
		return false;
	}
	if( !ok ) return false;
	if( method!=15 && SitCrc16( out, e->length )!=e->crc ) return false;
	return true;
}
