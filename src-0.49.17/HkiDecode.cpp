// WinHKI (.hki) container reader.  See HkiDecode.h for the layout.

#include "stdafx.h"
#include "HkiDecode.h"
#include "HkiCrypt.h"
#include "HkiPpmd.h"
#include "zlib/zlib.h"
#include "libbzip2/bzlib.h"

#include <stdlib.h>
#include <string.h>

#define HKI_MAX_MEMBER   (256UL * 1024UL * 1024UL)
#define HKI_SIG_LOCAL_OLD 0x05045C61UL
#define HKI_SIG_LOCAL_NEW 0x01494B48UL
#define HKI_SIG_CENTRAL   0x03025C61UL
#define HKI_SIG_EOCD      0x06054141UL
#define HKI_SIG_LOCAL_ZIP 0x04034B50UL
#define HKI_SIG_CENTRAL_ZIP 0x02014B50UL
#define HKI_SIG_EOCD_ZIP  0x06054B50UL

static WORD hkiGet16( const unsigned char* p )
{
	return (WORD)((WORD)p[0] | ((WORD)p[1] << 8));
}

static DWORD hkiGet32( const unsigned char* p )
{
	return (DWORD)p[0] | ((DWORD)p[1] << 8) |
	       ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

static bool hkiIsLocalSig( DWORD sig )
{
	return sig == HKI_SIG_LOCAL_OLD || sig == HKI_SIG_LOCAL_NEW ||
	       sig == HKI_SIG_LOCAL_ZIP;
}

static bool hkiIsCentralSig( DWORD sig )
{
	return sig == HKI_SIG_CENTRAL || sig == HKI_SIG_CENTRAL_ZIP;
}

static bool hkiIsEocdSig( DWORD sig )
{
	return sig == HKI_SIG_EOCD || sig == HKI_SIG_EOCD_ZIP;
}

static bool hkiReadAt( FILE* f, DWORD off, void* buf, DWORD n )
{
	if( !f || !buf ) return false;
	if( fseek(f, (long)off, SEEK_SET) != 0 ) return false;
	return n == 0 || fread(buf, 1, n, f) == n;
}

bool HkiCheckBuffer( const unsigned char* buf, unsigned long siz,
                     unsigned long fsize )
{
	DWORD sig;
	if( !buf || siz < 4 || fsize < 22 ) return false;
	sig = hkiGet32(buf);
	if( sig == HKI_SIG_LOCAL_OLD || sig == HKI_SIG_LOCAL_NEW )
	{
		WORD ver, method, fnl, exl;
		if( siz < 30 ) return false;
		ver = hkiGet16(buf + 4);
		method = hkiGet16(buf + 8);
		fnl = hkiGet16(buf + 26);
		exl = hkiGet16(buf + 28);
		if( ver != 0x4114 && ver != 0x412D ) return false;
		if( method != 0 && method != 8 && method != 252 &&
		    method != 253 && method != 254 && method != 255 )
			return false;
		if( fnl == 0 || (unsigned long)fnl >= MAX_PATH ) return false;
		if( (unsigned long)30 + fnl + exl > fsize ) return false;
		return true;
	}
	if( sig == HKI_SIG_EOCD )
	{
		WORD entries, comment;
		DWORD cd_size, cd_off;
		if( siz < 22 ) return false;
		entries = hkiGet16(buf + 10);
		cd_size = hkiGet32(buf + 12);
		cd_off = hkiGet32(buf + 16);
		comment = hkiGet16(buf + 20);
		if( entries == 0xffff ) return false;
		if( cd_off > fsize || cd_size > fsize - cd_off ) return false;
		if( (unsigned long)comment + 22 > fsize ) return false;
		return true;
	}
	return false;
}

static bool hkiFindEocd( FILE* f, DWORD fsize, DWORD* cd_off,
                         DWORD* cd_size, WORD* entries, DWORD* eocd_off )
{
	DWORD tail_len, tail_off, i;
	unsigned char* tail;
	bool found = false;
	if( fsize < 22 ) return false;
	tail_len = fsize < 65558UL ? fsize : 65558UL;
	tail_off = fsize - tail_len;
	tail = (unsigned char*)malloc(tail_len);
	if( !tail ) return false;
	if( !hkiReadAt(f, tail_off, tail, tail_len) )
	{
		free(tail);
		return false;
	}
	for( i = tail_len - 22 + 1; i-- > 0; )
	{
		DWORD sig = hkiGet32(tail + i);
		if( hkiIsEocdSig(sig) )
		{
			WORD comment = hkiGet16(tail + i + 20);
			if( tail_off + i + 22 + (DWORD)comment <= fsize )
			{
				*entries = hkiGet16(tail + i + 10);
				*cd_size = hkiGet32(tail + i + 12);
				*cd_off = hkiGet32(tail + i + 16);
				*eocd_off = tail_off + i;
				found = true;
				break;
			}
		}
	}
	free(tail);
	return found;
}

void HkiClose( HkiArchive* ar )
{
	if( !ar ) return;
	if( ar->fp ) { fclose(ar->fp); ar->fp = NULL; }
	if( ar->files ) { delete [] ar->files; ar->files = NULL; }
	ar->nfile = 0;
	ar->file_size = 0;
}

bool HkiOpen( const char* path, HkiArchive* ar )
{
	FILE* f = NULL;
	long sz;
	DWORD fsize, cd_off = 0, cd_size = 0, eocd_off = 0, pos, cd_end;
	WORD entries = 0;
	unsigned long i;
	HkiMember* files = NULL;

	if( !ar ) return false;
	memset(ar, 0, sizeof(*ar));
	if( !path ) return false;
	f = ::fopen(path, "rb");
	if( !f ) return false;
	if( fseek(f, 0, SEEK_END) != 0 ) { fclose(f); return false; }
	sz = ftell(f);
	if( sz < 22 || (unsigned long)sz > 0x7fffffffUL )
		{ fclose(f); return false; }
	fsize = (DWORD)sz;
	if( !hkiFindEocd(f, fsize, &cd_off, &cd_size, &entries, &eocd_off) )
		{ fclose(f); return false; }
	if( entries == 0xffff || entries > HKI_MAX_MEMBERS )
		{ fclose(f); return false; }
	if( cd_off > fsize || cd_size > fsize - cd_off )
		{ fclose(f); return false; }
	cd_end = cd_off + cd_size;

	files = new HkiMember[entries ? entries : 1];
	if( !files ) { fclose(f); return false; }
	memset(files, 0, sizeof(HkiMember) * (entries ? entries : 1));

	pos = cd_off;
	for( i = 0; i < entries; i++ )
	{
		unsigned char hdr[46];
		unsigned char raw[MAX_PATH];
		WORD fnl, exl, fcl;
		DWORD sig, attr;
		unsigned long total;
		HkiMember* m = &files[i];

		if( pos > cd_end || cd_end - pos < 46 ||
		    !hkiReadAt(f, pos, hdr, 46) )
			goto fail;
		sig = hkiGet32(hdr);
		if( !hkiIsCentralSig(sig) ) goto fail;
		m->flags = hkiGet16(hdr + 8);
		m->method = hkiGet16(hdr + 10);
		m->dtime = hkiGet16(hdr + 12);
		m->ddate = hkiGet16(hdr + 14);
		m->crc = hkiGet32(hdr + 16);
		m->csize = hkiGet32(hdr + 20);
		m->usize = hkiGet32(hdr + 24);
		fnl = hkiGet16(hdr + 28);
		exl = hkiGet16(hdr + 30);
		fcl = hkiGet16(hdr + 32);
		attr = hkiGet32(hdr + 38);
		m->local_off = hkiGet32(hdr + 42);
		m->attr = attr;
		if( fnl == 0 || fnl >= MAX_PATH ) goto fail;
		total = 46UL + (unsigned long)fnl + exl + fcl;
		if( total > cd_end - pos || total > fsize )
			goto fail;
		if( !hkiReadAt(f, pos + 46, raw, fnl) ) goto fail;
		pos += (DWORD)total;
		if( m->flags & 1 )
		{
			if( !HkiCryptBuffer(1, "101007681", 1, raw, fnl) )
				goto fail;
		}
		if( memchr(raw, 0, fnl) != NULL ) goto fail;
		memcpy(m->name, raw, fnl);
		m->name[fnl] = 0;
		{
			char* p;
			for( p = m->name; *p; p++ )
				if( *p == '/' ) *p = '\\';
		}
	}
	ar->fp = f;
	ar->files = files;
	ar->nfile = entries;
	ar->file_size = fsize;
	return true;

fail:
	delete [] files;
	fclose(f);
	return false;
}

const char* HkiMethodName( WORD method )
{
	switch( method )
	{
	case 0:
	case 255: return "stored";
	case 8:
	case 254: return "deflate";
	case 252: return "ppmd";
	case 253: return "bzip2";
	default: return "?";
	}
}

static bool hkiInflateZlibChunk( const unsigned char* src, unsigned long slen,
                                 unsigned char* dst, unsigned long dcap,
                                 unsigned long* dlen )
{
	z_stream zs;
	int err;
	memset(&zs, 0, sizeof(zs));
	*dlen = 0;
	if( slen > 0xffffffffUL || dcap > 0xffffffffUL ) return false;
	zs.next_in = (Bytef*)src;
	zs.avail_in = (uInt)slen;
	zs.next_out = dst;
	zs.avail_out = (uInt)dcap;
	err = inflateInit2(&zs, 15);
	if( err != Z_OK ) return false;
	for( ;; )
	{
		uInt old_in = zs.avail_in;
		uInt old_out = zs.avail_out;
		err = inflate(&zs, Z_NO_FLUSH);
		if( err == Z_STREAM_END ) break;
		if( err != Z_OK )
		{
			inflateEnd(&zs);
			return false;
		}
		if( old_in == zs.avail_in && old_out == zs.avail_out &&
		    zs.avail_out == 0 )
		{
			inflateEnd(&zs);
			return false;
		}
		if( old_in == zs.avail_in && old_out == zs.avail_out && err == Z_OK )
		{
			inflateEnd(&zs);
			return false;
		}
	}
	*dlen = (unsigned long)zs.total_out;
	err = (zs.avail_in == 0) ? Z_OK : Z_DATA_ERROR;
	inflateEnd(&zs);
	return err == Z_OK;
}

static bool hkiInflateBzip2Chunk( const unsigned char* src, unsigned long slen,
                                  unsigned char* dst, unsigned long dcap,
                                  unsigned long* dlen )
{
	unsigned int got;
	int r;
	*dlen = 0;
	if( slen > 0xffffffffUL || dcap > 0xffffffffUL ) return false;
	got = (unsigned int)dcap;
	r = BZ2_bzBuffToBuffDecompress((char*)dst, &got, (char*)src,
	                               (unsigned int)slen, 0, 0);
	if( r != BZ_OK ) return false;
	*dlen = (unsigned long)got;
	return true;
}

static bool hkiReadChunk( FILE* f, DWORD* cursor, DWORD end,
                          unsigned long maxlen, unsigned char** buf,
                          unsigned long* bufcap, unsigned long* len )
{
	DWORD clen;
	unsigned char lb[4];
	if( *cursor > end || end - *cursor < 4 ) return false;
	if( !hkiReadAt(f, *cursor, lb, 4) ) return false;
	clen = hkiGet32(lb);
	*cursor += 4;
	if( clen > end - *cursor || clen > maxlen ) return false;
	if( clen > *bufcap )
	{
		unsigned char* nb = (unsigned char*)realloc(*buf, clen ? clen : 1);
		if( !nb ) return false;
		*buf = nb;
		*bufcap = clen;
	}
	if( clen && !hkiReadAt(f, *cursor, *buf, clen) ) return false;
	*cursor += clen;
	*len = clen;
	return true;
}

static bool hkiExtractPlainStored( FILE* in, DWORD off, DWORD csize,
                                   DWORD usize, FILE* out, DWORD* crc_out )
{
	unsigned char buf[65536];
	DWORD left = csize, total = 0;
	uLong crc = 0;
	if( csize != usize ) return false;
	if( fseek(in, (long)off, SEEK_SET) != 0 ) return false;
	while( left )
	{
		DWORD n = left > sizeof(buf) ? (DWORD)sizeof(buf) : left;
		if( fread(buf, 1, n, in) != n ) return false;
		if( fwrite(buf, 1, n, out) != n ) return false;
		crc = crc32(crc, buf, n);
		left -= n;
		total += n;
	}
	if( total != usize ) return false;
	*crc_out = (DWORD)crc;
	return true;
}

static bool hkiExtractPlainDeflate( FILE* in, DWORD off, DWORD csize,
                                    DWORD usize, FILE* out, DWORD* crc_out )
{
	unsigned char inbuf[32768];
	unsigned char outbuf[32768];
	z_stream zs;
	DWORD left = csize, total = 0;
	uLong crc = 0;
	int err;
	memset(&zs, 0, sizeof(zs));
	if( fseek(in, (long)off, SEEK_SET) != 0 ) return false;
	err = inflateInit2(&zs, -15);
	if( err != Z_OK ) return false;
	while( left )
	{
		DWORD n = left > sizeof(inbuf) ? (DWORD)sizeof(inbuf) : left;
		if( fread(inbuf, 1, n, in) != n )
			{ inflateEnd(&zs); return false; }
		left -= n;
		zs.next_in = inbuf;
		zs.avail_in = (uInt)n;
		while( zs.avail_in )
		{
			uInt before_in = zs.avail_in;
			uInt got;
			zs.next_out = outbuf;
			zs.avail_out = (uInt)sizeof(outbuf);
			err = inflate(&zs, Z_NO_FLUSH);
			if( err != Z_OK && err != Z_STREAM_END )
				{ inflateEnd(&zs); return false; }
			got = (uInt)sizeof(outbuf) - zs.avail_out;
			if( got )
			{
				if( total > usize || got > usize - total ||
				    fwrite(outbuf, 1, got, out) != got )
					{ inflateEnd(&zs); return false; }
				crc = crc32(crc, outbuf, got);
				total += got;
			}
			if( err == Z_STREAM_END )
			{
				inflateEnd(&zs);
				if( zs.avail_in != 0 || left != 0 || total != usize )
					return false;
				*crc_out = (DWORD)crc;
				return true;
			}
			if( got == 0 && before_in == zs.avail_in )
				{ inflateEnd(&zs); return false; }
		}
	}
	inflateEnd(&zs);
	return false;
}
int HkiExtractMember( HkiArchive* ar, unsigned long index,
                      const char* outpath, const char* password )
{
	unsigned char lh[30];
	unsigned char h[50];
	unsigned char ver[16];
	DWORD sig, lfn, lex, data_off, method;
	DWORD enc = 0xffff, ver_crc = 0;
	unsigned char algo = 0, compflag = 0;
	DWORD chunk_size = 0, blob_size = 0, hdr_usize = 0, hdr_crc = 0;
	DWORD chunks = 0;
	FILE* out = NULL;
	uLong crc = 0;
	DWORD cursor, blob_end;
	unsigned char* inbuf = NULL;
	unsigned long inbuf_cap = 0;
	unsigned char* outbuf = NULL;
	unsigned long outbuf_cap = 0;
	int ret = HKI_EXTRACT_ERROR;

	if( !ar || !ar->fp || !outpath || index >= ar->nfile )
		return HKI_EXTRACT_ERROR;
	{
		HkiMember* m = &ar->files[index];
		if( m->local_off > ar->file_size ||
		    ar->file_size - m->local_off < 30 )
			return HKI_EXTRACT_ERROR;
		if( !hkiReadAt(ar->fp, m->local_off, lh, 30) )
			return HKI_EXTRACT_ERROR;
		sig = hkiGet32(lh);
		if( !hkiIsLocalSig(sig) ) return HKI_EXTRACT_ERROR;
		lfn = hkiGet16(lh + 26);
		lex = hkiGet16(lh + 28);
		if( lfn > ar->file_size - m->local_off - 30 ) return HKI_EXTRACT_ERROR;
		data_off = m->local_off + 30 + lfn + lex;
		if( data_off > ar->file_size ) return HKI_EXTRACT_ERROR;

		if( m->usize > HKI_MAX_MEMBER )
			return HKI_EXTRACT_ERROR;
		method = m->method;
		if( method == 0 || method == 8 )
		{
			DWORD want_crc = m->crc;
			DWORD got_crc = 0;
			bool ok;
			if( m->local_off > 0x7fffffffUL ) return HKI_EXTRACT_ERROR;
			if( m->csize > ar->file_size - data_off )
				return HKI_EXTRACT_ERROR;
			if( method == 0 && m->csize != m->usize )
				return HKI_EXTRACT_ERROR;
			out = ::fopen(outpath, "wb");
			if( !out ) return HKI_EXTRACT_ERROR;
			if( method == 0 )
				ok = hkiExtractPlainStored(ar->fp, data_off,
					m->csize, m->usize, out, &got_crc);
			else
				ok = hkiExtractPlainDeflate(ar->fp, data_off,
					m->csize, m->usize, out, &got_crc);
			fclose(out);
			out = NULL;
			if( ok && got_crc == want_crc )
				return HKI_EXTRACT_OK;
			DeleteFile(outpath);
			return HKI_EXTRACT_ERROR;
		}
		if( method < 252 || method > 255 )
			return HKI_EXTRACT_ERROR;
		if( m->csize < 50 || m->csize > ar->file_size - data_off )
			return HKI_EXTRACT_ERROR;
		if( !hkiReadAt(ar->fp, data_off, h, 50) )
			return HKI_EXTRACT_ERROR;
		chunk_size = hkiGet32(h);
		blob_size = hkiGet32(h + 4);
		hdr_usize = hkiGet32(h + 8);
		hdr_crc = hkiGet32(h + 12);
		chunks = hkiGet32(h + 16);
		algo = h[20];
		compflag = h[21];
		enc = hkiGet16(h + 22);
		ver_crc = hkiGet32(h + 24);
		memcpy(ver, h + 28, 16);
		if( blob_size < 50 || blob_size > m->csize ||
		    blob_size > ar->file_size - data_off )
			return HKI_EXTRACT_ERROR;
		if( hdr_usize != m->usize || hdr_crc != m->crc )
			return HKI_EXTRACT_ERROR;
		if( chunks > (blob_size - 50) / 4 )
			return HKI_EXTRACT_ERROR;
		if( compflag > 1 ) return HKI_EXTRACT_ERROR;
		if( compflag && algo > 2 ) return HKI_EXTRACT_ERROR;
		if( enc != 0xffff && enc > 7 ) return HKI_EXTRACT_ERROR;
		(void)chunk_size;

		if( enc != 0xffff )
		{
			if( !password || !*password )
				return HKI_EXTRACT_NEEDPASS;
			if( !HkiCryptBuffer((int)enc, password, 1, ver, 16) )
				return HKI_EXTRACT_ERROR;
			if( (DWORD)crc32(0L, ver, 16) != ver_crc )
				return HKI_EXTRACT_BADPASS;
		}

		blob_end = data_off + blob_size;
		cursor = data_off + 50;
		if( compflag && chunks )
		{
			outbuf_cap = (unsigned long)m->usize;
			if( outbuf_cap == 0 ) outbuf_cap = 1;
			outbuf = (unsigned char*)malloc(outbuf_cap);
			if( !outbuf ) return HKI_EXTRACT_ERROR;
		}
		out = ::fopen(outpath, "wb");
		if( !out ) { free(outbuf); return HKI_EXTRACT_ERROR; }

		{
			unsigned long ci;
			unsigned long chunk_got = 0;
			unsigned long total = 0;
			for( ci = 0; ci < chunks; ci++ )
			{
				unsigned long clen = 0;
				unsigned long cap = (unsigned long)(m->usize - total);
				if( !hkiReadChunk(ar->fp, &cursor, blob_end, HKI_MAX_CHUNK,
				                  &inbuf, &inbuf_cap, &clen) )
					goto cleanup;
				if( enc != 0xffff && clen &&
				    !HkiCryptBuffer((int)enc, password, 1, inbuf, clen) )
					goto cleanup;
				if( compflag == 0 )
				{
					chunk_got = clen;
					if( chunk_got > cap ) goto cleanup;
					if( chunk_got && fwrite(inbuf, 1, chunk_got, out) != chunk_got )
						goto cleanup;
					crc = crc32(crc, inbuf, (uInt)chunk_got);
				}
				else if( algo == 0 )
				{
					if( !hkiInflateZlibChunk(inbuf, clen, outbuf, cap,
					                         &chunk_got) )
						goto cleanup;
					if( chunk_got && fwrite(outbuf, 1, chunk_got, out) != chunk_got )
						goto cleanup;
					crc = crc32(crc, outbuf, (uInt)chunk_got);
				}
				else if( algo == 1 )
				{
					if( !hkiInflateBzip2Chunk(inbuf, clen, outbuf, cap,
					                          &chunk_got) )
						goto cleanup;
					if( chunk_got && fwrite(outbuf, 1, chunk_got, out) != chunk_got )
						goto cleanup;
					crc = crc32(crc, outbuf, (uInt)chunk_got);
				}
				else
				{
					if( !HkiPpmdDecode(inbuf, clen, outbuf, cap, &chunk_got) )
						goto cleanup;
					if( chunk_got && fwrite(outbuf, 1, chunk_got, out) != chunk_got )
						goto cleanup;
					crc = crc32(crc, outbuf, (uInt)chunk_got);
				}
				if( chunk_got > m->usize - total ) goto cleanup;
				total += chunk_got;
			}
			if( cursor != blob_end ) goto cleanup;
			if( total != m->usize ) goto cleanup;
			if( (DWORD)crc != m->crc ) goto cleanup;
			fclose(out); out = NULL;
			free(outbuf); outbuf = NULL;
			free(inbuf); inbuf = NULL;
			return HKI_EXTRACT_OK;
		}
	}
cleanup:
	if( out ) fclose(out);
	if( outbuf ) free(outbuf);
	if( inbuf ) free(inbuf);
	DeleteFile(outpath);
	return ret;
}
