// StuffIt 5 banner container.  See Sit5Decode.h.

#include "stdafx.h"
#include "Sit5Decode.h"
extern "C" {
#include "unsqx/crypt/md5.h"
}

#define SIT5_HEADER_LEN		100
#define SIT5_ID				0xA5A5A5A5UL
#define SIT5_VERSION		5
#define SIT5_KEY_LEN		5
#define SIT5_EXE_STUB		0x1A000UL

#define AF_14BYTES			0x10
#define AF_COMMENT			0x20
#define AF_NAMES			0x40
#define AF_CRYPTED			0x80
#define EF_DIRECTORY		0x40
#define EF_CRYPTED			0x20

static DWORD s5_be32( const BYTE *p )
{
	return ((DWORD)p[0]<<24)|((DWORD)p[1]<<16)|((DWORD)p[2]<<8)|p[3];
}
static WORD s5_be16( const BYTE *p )
{
	return (WORD)(((WORD)p[0]<<8)|p[1]);
}

static void s5_md5_5( const BYTE *data, DWORD len, BYTE out[5] )
{
	MD5CTX c;
	BYTE digest[16];
	MD5Init( &c );
	MD5Update( &c, (unsigned char*)data, len );
	MD5Final( digest, &c );
	memcpy( out, digest, 5 );
}

static bool s5_add( Sit5Archive *arc, const char *name, BYTE method,
					bool resource, DWORD len, DWORD complen, DWORD off,
					WORD crc, WORD date, bool encrypted, const BYTE *key )
{
	Sit5Entry *e;
	if( arc->n>=SIT5_MAX_ENTRIES ) return false;
	e = &arc->entries[arc->n++];
	lstrcpyn( e->name, name, MAX_PATH );
	e->method = method;
	e->resource = resource;
	e->length = len;
	e->complen = complen;
	e->offset = off;
	e->crc = crc;
	e->date = date;
	e->encrypted = encrypted;
	if( key ) memcpy( e->key, key, 5 ); else memset( e->key, 0, 5 );
	return true;
}

static bool s5_banner( const BYTE *b )
{
	static const char banner[] =
		"StuffIt (c)1997-     Aladdin Systems, Inc., http://www.aladdinsys.com/StuffIt/\r\n";
	int i;
	if( memcmp( b, banner, 16 )!=0 ) return false;
	// four wildcard year digits at 16..20
	if( memcmp( b+20, banner+20, sizeof(banner)-1-20 )!=0 ) return false;
	return true;
}

bool Sit5Open( const char *fname, Sit5Archive *arc, const char *password )
{
	FILE *fp;
	long fsize;
	DWORD base = 0;
	DWORD flags, firstoffs;
	WORD numfiles;
	DWORD pos, count = 0;
	struct Sit5Dir { DWORD off; char path[MAX_PATH]; };
	struct Sit5Dir *dirs;
	int ndirs = 0;
	bool ok = false;

	memset( arc, 0, sizeof(*arc) );
	fp = fopen( fname, "rb" );
	if( !fp ) return false;
	fseek( fp, 0, SEEK_END ); fsize = ftell( fp ); fseek( fp, 0, SEEK_SET );
	if( fsize < SIT5_HEADER_LEN ) { fclose(fp); return false; }

	arc->img = (BYTE*)new BYTE[fsize];
	if( fread( arc->img, 1, fsize, fp )!=(size_t)fsize )
		{ fclose(fp); delete [] arc->img; arc->img=NULL; return false; }
	fclose( fp );
	arc->len = (DWORD)fsize;
	arc->entries = (Sit5Entry*)new BYTE[SIT5_MAX_ENTRIES*sizeof(Sit5Entry)];
	memset( arc->entries, 0, SIT5_MAX_ENTRIES*sizeof(Sit5Entry) );
	dirs = (struct Sit5Dir*)new BYTE[SIT5_MAX_ENTRIES*sizeof(struct Sit5Dir)];
	if( !s5_banner( arc->img ) )
	{
		// SFX: MZ with a fixed signature at 4100, fixed-size stub
		BYTE sig[4];
		if( fsize < 4104 || arc->img[0]!='M' || arc->img[1]!='Z') goto fail;
		memcpy( sig, arc->img+4100, 4 );
		if( s5_be32(sig)!=0x4203E853UL) goto fail;
		base = SIT5_EXE_STUB;
		if( base+100 > arc->len) goto fail;
		if( !s5_banner( arc->img+base )) goto fail;
	}
	{
		const BYTE *h = arc->img + base;
		if( h[82]!=SIT5_VERSION ) goto fail;
		flags = h[83];
		numfiles = s5_be16( h+92 );
		firstoffs = s5_be32( h+94 );
		pos = base + SIT5_HEADER_LEN;

		if( flags & AF_14BYTES ) pos += 14;
		if( flags & AF_COMMENT )
		{
			WORD cs = s5_be16( arc->img+pos );
			WORD lb = s5_be16( arc->img+pos+2 );
			pos += 4;
			if( flags & AF_CRYPTED )
			{
				if( pos>=arc->len || arc->img[pos]!=5) goto fail;
				pos++;
				if( pos+5>arc->len) goto fail;
				arc->crypted = true;
				if( password )
				{
					BYTE ak[5], chk[5];
					s5_md5_5( (const BYTE*)password, (DWORD)strlen(password), ak );
					s5_md5_5( ak, 5, chk );
					if( memcmp( chk, arc->img+pos, 5 )!=0) goto fail;
					memcpy( arc->archivekey, ak, 5 );
				}
				pos += 5;
			}
			if( flags & AF_NAMES )
			{
				WORD ln = s5_be16( arc->img+pos );
				pos += 2 + (DWORD)ln*20;
			}
			pos += cs;
			pos += lb;
		}
		else if( flags & AF_CRYPTED )
		{
			if( pos>=arc->len || arc->img[pos]!=5) goto fail;
			pos++;
			if( pos+5>arc->len) goto fail;
			arc->crypted = true;
			if( password )
			{
				BYTE ak[5], chk[5];
				s5_md5_5( (const BYTE*)password, (DWORD)strlen(password), ak );
				s5_md5_5( ak, 5, chk );
				if( memcmp( chk, arc->img+pos, 5 )!=0)
				{
					goto fail;
				}
				memcpy( arc->archivekey, ak, 5 );
			}
			pos += 5;
			if( flags & AF_NAMES )
			{
				WORD ln = s5_be16( arc->img+pos );
				pos += 2 + (DWORD)ln*20;
			}
		}
		else if( flags & AF_NAMES )
		{
			WORD ln = s5_be16( arc->img+pos );
			pos += 2 + (DWORD)ln*20;
		}
		pos = base + firstoffs;
		
	}

	while( pos+48<=arc->len && arc->n<SIT5_MAX_ENTRIES )
	{
		const BYTE *e = arc->img + pos;
		WORD hdrsize, namelen, eflags;
		DWORD diroffs, dlen, dcomp;
		WORD dcrc;
		BYTE dmethod, passlen;
		bool isdir, hasres, encrypted;
		BYTE rkey[5];
		DWORD dlenr=0, dcompr=0;
		WORD rcrc=0;
		BYTE rmethod=0;
		char full[MAX_PATH];
		DWORD datastart;

		if( s5_be32(e)!=SIT5_ID ) goto fail;
		hdrsize = s5_be16( e+6 );
		if( hdrsize<48 || pos+hdrsize>arc->len) goto fail;
		eflags = e[9];
		isdir = (eflags & EF_DIRECTORY)!=0;
		encrypted = (eflags & EF_CRYPTED)!=0;
		diroffs = s5_be32( e+26 );
		namelen = s5_be16( e+30 );
		dlen = s5_be32( e+34 );
		dcomp = s5_be32( e+38 );
		dcrc = s5_be16( e+42 );
		{
			DWORD q = pos+48;
			DWORD nameend = q + namelen;
			if( nameend>pos+hdrsize) goto fail;
			{
				char name[MAX_PATH];
				int n = namelen < MAX_PATH-1 ? namelen : MAX_PATH-1;
				memcpy( name, e+48, n ); name[n] = 0;
				if( diroffs!=0 )
				{
					int k;
					for( k=0; k<ndirs; k++ )
						if( dirs[k].off==diroffs ) break;
					if( k<ndirs ) wsprintf( full, "%s/%s", dirs[k].path, name );
					else lstrcpyn( full, name, MAX_PATH );
				}
				else lstrcpyn( full, name, MAX_PATH );
			}
			q = nameend;
			if( q+4<=pos+hdrsize )
			{
				WORD cs = s5_be16( arc->img+q );
				if( (DWORD)cs+4 <= pos+hdrsize-q ) q += 2+2+cs;
			}
			if( isdir && dlen==0xFFFFFFFFUL )
			{
				count++;
				pos = q;
				continue;
			}
			if( q+22>arc->len) goto fail;
			{
				WORD something = s5_be16( arc->img+q );
				hasres = (something & 1)!=0;
				q += 2+2+4+4+2;
				q += (e[4]==1) ? 22 : 18;
				dmethod = e[46];
				passlen = e[47];
				if( q>arc->len) goto fail;
				memset( rkey, 0, 5 );
				if( hasres )
				{
					if( q+11>arc->len) goto fail;
					dlenr = s5_be32( arc->img+q ); q+=4;
					dcompr = s5_be32( arc->img+q ); q+=4;
					rcrc = s5_be16( arc->img+q ); q+=2+2;
					rmethod = arc->img[q++];
					if( q>=arc->len) goto fail;
					{
						BYTE pl = arc->img[q++];
						if( encrypted && dlenr )
						{
							if( pl!=5 || q+5>arc->len) goto fail;
							memcpy( rkey, arc->img+q, 5 ); q+=5;
						}
					}
				}
			}
			if( isdir )
			{
				WORD kids = s5_be16( e+46 );
				if( ndirs<SIT5_MAX_ENTRIES )
				{
					dirs[ndirs].off = pos;
					lstrcpyn( dirs[ndirs].path, full, MAX_PATH );
					ndirs++;
				}
				count += kids;
				pos = q;
				continue;
			}
				if( encrypted && dlen )
				{
					if( passlen!=5 || pos+hdrsize+5>arc->len) goto fail;
					memcpy( rkey, arc->img+pos+hdrsize, 5 );
				}
			datastart = q;
			if( datastart+dcompr+dcomp > arc->len) goto fail;
			if( dlenr!=0 )
			{
				if( !s5_add( arc, full, rmethod, true, dlenr, dcompr,
							 datastart, rcrc, s5_be16(e+10), encrypted, rkey ) )
					goto fail;
			}
			if( dlen!=0 || !hasres )
			{
				if( !s5_add( arc, full, dmethod, false, dlen, dcomp,
							 datastart+dcompr, dcrc, s5_be16(e+10), encrypted, rkey ) )
					goto fail;
			}
			pos = datastart + dcompr + dcomp;
		}
		count++;
	}
	delete [] (BYTE*)dirs;
	ok = true;
	
fail:
	if(!ok)
	if(!ok)
	if( !ok ) { delete [] (BYTE*)arc->entries; arc->entries=NULL; arc->n=0; }
	return ok;
}

void Sit5Close( Sit5Archive *arc )
{
	if( !arc ) return;
	if( arc->entries ) { delete [] (BYTE*)arc->entries; arc->entries=NULL; }
	if( arc->img ) { delete [] arc->img; arc->img=NULL; }
	arc->n = 0;
}

bool Sit5DecodeFork( Sit5Archive *arc, const Sit5Entry *e, BYTE *out )
{
	const BYTE *raw;
	BYTE method = e->method & 0x0F;
	DWORD consumed = 0;
	bool ok;

	if( e->offset+e->complen > arc->len ) return false;
	if( e->length==0 ) return true;
	BYTE *buf = NULL;
	raw = arc->img + e->offset;
	if( e->encrypted )
	{
		if( !arc->crypted || !arc->archivekey[0] ) return false;
		buf = new BYTE[e->complen];
		memcpy( buf, raw, e->complen );
		{
			BYTE key[10];
			SitRc4 rc;
			memcpy( key, arc->archivekey, 5 );
			memcpy( key+5, e->key, 5 );
			SitRc4Init( &rc, key, 10 );
			SitRc4Apply( &rc, buf, (int)e->complen );
		}
		raw = buf;
	}
	switch( method )
	{
	case 0:
		if( e->complen < e->length ) { ok=false; break; }
		memcpy( out, raw, e->length ); ok = true; break;
	case 1:
		ok = SitRle90Decode( raw, e->complen, &consumed, out, e->length, false );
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
		ok = false;
		break;
	}
	if( buf ) delete [] buf;
	
	if( !ok ) return false;
	if( method!=15 && SitCrc16( out, e->length )!=e->crc ) return false;
	return true;
}
