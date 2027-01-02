#include "stdafx.h"
#include "ZooTool.h"
#include "ZooFormat.h"
#include "LzhDecoder2.h"
#include <string.h>

struct ZooOutCtx
{
	unsigned short crc;
	DWORD produced;
	DWORD limit;
	bool err;
};

static void ZooOutCb( const unsigned char* p, unsigned int n, void* ctx )
{
	ZooOutCtx* c = (ZooOutCtx*)ctx;
	if( !c || c->err )
		return;
	if( c->produced > c->limit || (DWORD)n > c->limit - c->produced )
		{ c->err = true; return; }
	if( n )
	{
		c->crc = ZooFmtCrcUpdate( c->crc, p, (unsigned long)n );
		c->produced += (DWORD)n;
	}
}

/* ------------------------------------------------------------------ */
/* ZOO method 1: LZW with 9..13-bit little-endian codes               */
/* ------------------------------------------------------------------ */

struct ZooBitIn
{
	FILE* fp;
	DWORD left;
	unsigned char buf[8192];
	int pos;
	int len;
	unsigned long bitbuf;
	int bits;
};

static bool ZooBitFill( ZooBitIn* z )
{
	DWORD want;
	int got;
	if( z->pos < z->len )
		return true;
	if( z->left == 0 )
		return false;
	want = z->left > sizeof(z->buf) ? (DWORD)sizeof(z->buf) : z->left;
	got = (int)fread( z->buf, 1, (size_t)want, z->fp );
	if( got <= 0 )
		{ z->left = 0; return false; }
	z->left -= (DWORD)got;
	z->pos = 0;
	z->len = got;
	return true;
}

static bool ZooBitGet( ZooBitIn* z, int n, unsigned int* out )
{
	while( z->bits < n )
	{
		if( !ZooBitFill(z) )
			return false;
		z->bitbuf |= (unsigned long)z->buf[z->pos++] << z->bits;
		z->bits += 8;
	}
	*out = (unsigned int)(z->bitbuf & ((1UL << n) - 1));
	z->bitbuf >>= n;
	z->bits -= n;
	return true;
}

struct ZooLzwOut
{
	FILE* fp;
	unsigned char buf[8192];
	int pos;
	ZooOutCtx* ctx;
};

static void ZooLzwFlush( ZooLzwOut* o )
{
	if( o->pos <= 0 )
		return;
	if( o->ctx->err )
		{ o->pos = 0; return; }
	if( o->ctx->produced > o->ctx->limit ||
	    (DWORD)o->pos > o->ctx->limit - o->ctx->produced )
		{ o->ctx->err = true; o->pos = 0; return; }
	if( fwrite( o->buf, 1, (size_t)o->pos, o->fp ) != (size_t)o->pos )
		{ o->ctx->err = true; o->pos = 0; return; }
	o->ctx->crc = ZooFmtCrcUpdate( o->ctx->crc, o->buf, (unsigned long)o->pos );
	o->ctx->produced += (DWORD)o->pos;
	o->pos = 0;
}

static void ZooLzwPut( ZooLzwOut* o, unsigned int c )
{
	if( o->ctx->err )
		return;
	if( o->ctx->produced + (DWORD)o->pos >= o->ctx->limit )
		{ o->ctx->err = true; return; }
	o->buf[o->pos++] = (unsigned char)c;
	if( o->pos >= (int)sizeof(o->buf) )
		ZooLzwFlush( o );
}

static bool ZooDecodeLzw( FILE* in, FILE* out, DWORD insize, DWORD outsize,
					  ZooOutCtx* oc )
{
	const unsigned int CLEAR = 256;
	const unsigned int Z_EOF = 257;
	const unsigned int FIRST_FREE = 258;
	const unsigned int MAXMAX = 8192;
	ZooBitIn zin;
	ZooLzwOut lzo;
	unsigned long* nxt;
	unsigned char* ch;
	unsigned int* stack;
	unsigned int nbits, max_code, free_code;
	unsigned int old_code, fin_char;
	bool have_old, ok;

	oc->crc = 0;
	oc->produced = 0;
	oc->limit = outsize;
	oc->err = false;

	nxt = new unsigned long[MAXMAX + 8];
	ch = new unsigned char[MAXMAX + 8];
	stack = new unsigned int[MAXMAX + 8];
	if( !nxt || !ch || !stack )
		{
		delete [] nxt; delete [] ch; delete [] stack;
		return false;
		}

	zin.fp = in;
	zin.left = insize;
	zin.pos = zin.len = 0;
	zin.bitbuf = 0;
	zin.bits = 0;

	lzo.fp = out;
	lzo.pos = 0;
	lzo.ctx = oc;

	nbits = 9;
	max_code = 512;
	free_code = FIRST_FREE;
	old_code = 0;
	fin_char = 0;
	have_old = false;
	ok = true;

	for( ;; )
	{
		unsigned int code;
		if( !ZooBitGet( &zin, (int)nbits, &code ) )
			{ ok = false; break; }
		if( code == Z_EOF )
			break;
		if( code == CLEAR )
		{
			nbits = 9;
			max_code = 512;
			free_code = FIRST_FREE;
			have_old = false;
			continue;
		}
		if( !have_old )
		{
			if( code > 255 )
				{ ok = false; break; }
			old_code = code;
			fin_char = code;
			have_old = true;
			ZooLzwPut( &lzo, code );
			if( oc->err ) { ok = false; break; }
			continue;
		}
		{
			unsigned int in_code = code;
			int sp = 0;
			int steps = 0;
			if( code >= free_code )
			{
				if( code != free_code )
					{ ok = false; break; }
				code = old_code;
				if( sp >= MAXMAX ) { ok = false; break; }
				stack[sp++] = fin_char;
			}
			while( code > 255 )
			{
				if( code >= free_code || steps++ >= (int)MAXMAX ||
				    sp >= (int)MAXMAX )
					{ ok = false; break; }
				stack[sp++] = ch[code];
				code = (unsigned int)nxt[code];
			}
			if( !ok ) break;
			fin_char = code;
			if( sp >= (int)MAXMAX ) { ok = false; break; }
			stack[sp++] = fin_char;
			while( sp > 0 )
			{
				ZooLzwPut( &lzo, stack[--sp] );
				if( oc->err ) break;
			}
			if( oc->err ) { ok = false; break; }
			if( free_code < MAXMAX )
			{
				ch[free_code] = (unsigned char)fin_char;
				nxt[free_code] = old_code;
				free_code++;
				if( free_code >= max_code )
				{
					if( nbits < 13 )
					{
						nbits++;
						max_code <<= 1;
					}
				}
			}
			old_code = in_code;
		}
	}
	ZooLzwFlush( &lzo );
	if( oc->err ) ok = false;
	delete [] nxt;
	delete [] ch;
	delete [] stack;
	return ok;
}

static unsigned long zoo_le32( const unsigned char* p )
{
	return (unsigned long)p[0] |
	       ((unsigned long)p[1] << 8) |
	       ((unsigned long)p[2] << 16) |
	       ((unsigned long)p[3] << 24);
}

bool CZooTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	(void)fname;
//--------------------------------------------------------------------//

	// 小さすぎ
	if( ZF_MINZOOHSIZ+4 > siz )
		return false;
	// 書庫ヘッダでチェック
	unsigned long zoo_start = zoo_le32( hdr+24 );
	unsigned long zoo_minus = zoo_le32( hdr+28 );
	if( ZF_ZOO_TAG != zoo_le32( hdr+20 )
	 || 0 != (zoo_start+zoo_minus)
	 || zoo_start < ZF_MINZOOHSIZ
	 || zoo_start > siz-4 )
		return false;
	// 一個目のエントリでチェック
	return ( ZF_ZOO_TAG == zoo_le32( hdr+zoo_start ) );
}

bool CZooTool::Extract( LPCSTR fname,LPCSTR ddir )
{
	(void)ddir;
	FILE* zoo = fopen( fname,"rb" );
	if( !zoo ) return false;

	long fsize = ZooFmtFileSize( zoo );
	if( fsize < 0 || fseek( zoo, 0, SEEK_SET ) != 0 )
		{ fclose( zoo ); return false; }

	ZooFmtHeader zh;
	if( !ZooFmtReadHeader( zoo, fsize, &zh ) )
		{ fclose( zoo ); return false; }

	// 作業用メモリ確保
	bool ok = true;
	long dirPos = zh.zoo_start;

	for( ;; )
	{
		ZooFmtEntry e;
		if( !ZooFmtReadEntry( zoo, dirPos, fsize, &e ) ||
		    e.zoo_tag != ZF_ZOO_TAG )
			{ ok = false; break; }
		if( e.next == 0 )
			break;                              /* END OF CHAIN */
		long nextPos = e.next;
		if( nextPos <= dirPos ||
		    (unsigned long)nextPos >= (unsigned long)fsize )
			{ ok = false; break; }

		if( e.deleted )
			{ dirPos = nextPos; continue; }
		if( e.packing_method > 2 ||
		    e.org_size > 0x7FFFFFFFUL || e.size_now > 0x7FFFFFFFUL ||
		    e.offset < 0 ||
		    (unsigned long)e.offset > (unsigned long)fsize ||
		    e.size_now > (unsigned long)(fsize - e.offset) )
			{ ok = false; break; }

		{
			// 出力先ファイル名取得…
			char outname[ZF_PATHSIZE + ZF_LFNAMESIZE + 64];
			ZooFmtBuildName( &e, &zh, 0, outname, sizeof(outname) );
			/* 出力先ファイル名取得…
			char* outname =	kiutil::pathMake(
				(direntry.namlen!=0)?direntry.lfname:direntry.fname);*/

			if (m_Endflg) { fclose(zoo); return true; }//追加 By Bonty
			//ワイルドカード処理
			if (!CheckStr(outname))//追加 By Bonty
			{
				dirPos = nextPos;
				continue;
			}
			char* path = kiutil::pathMake( outname );
			if( lstrlen(path) == 0 )
				{ dirPos = nextPos; continue; }

			FILE* out = fopen( path,"wb" );
			if( out == NULL )
			{
				DWORD at = GetFileAttributes(path);
				if( at != 0xFFFFFFFF )
					{ dirPos = nextPos; continue; }
				ok = false;
				break;
			}

			ZooOutCtx oc;
			oc.crc = 0;
			oc.produced = 0;
			oc.limit = e.org_size;
			oc.err = false;
			bool decok = true;
			if( fseek( zoo, e.offset, SEEK_SET ) != 0 )
				decok = false;
			if( decok )
			{
				switch( e.packing_method )
				{
				case 0:
					if( e.size_now != e.org_size )
						decok = false;
					else
					{
						CLzhDecoder2 lzh;
						lzh.Decode( LH0, zoo, e.size_now, out, e.org_size,
						            ZooOutCb, &oc );
					}
					break;
				case 1:
					decok = ZooDecodeLzw( zoo, out, e.size_now,
					                       e.org_size, &oc );
					break;
				case 2:
					{
						CLzhDecoder2 lzh;
						lzh.Decode( LH5, zoo, e.size_now, out, e.org_size,
						            ZooOutCb, &oc );
					}
					break;
				}
			}
			fclose( out );
			if( !decok || oc.err || oc.produced != e.org_size ||
			    oc.crc != e.file_crc )
			{
				DeleteFile( path );
				ok = false;
				break;
			}
			kiutil::timeSet( path, (WORD)e.date, (WORD)e.time );
		}
		dirPos = nextPos;
	}

	// 作業用メモリ解放
	fclose( zoo );
	return ok;
}
