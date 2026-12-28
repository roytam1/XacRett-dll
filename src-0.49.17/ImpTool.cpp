
#include "stdafx.h"
#include "ImpTool.h"
#include <stdlib.h>
#include <string.h>

// IMP_DIR_ENTRY flags
#define DFLAG_DIR     1
#define DFLAG_E8SHORT 2
#define DFLAG_E8LONG  4

// IMP_HEADER flags
#define HFLAG_MULTIVOL 1
#define HFLAG_LASTVOL  2
#define HFLAG_BLOWFISH 4

// methods
#define METHOD_STORE   0
#define METHOD_LZ77    1
#define METHOD_BWT     2
#define METHOD_LZ77_MM 3

// LZ77
#define NLLCODES 288 /* Number of literal-length codes */
#define NDCODES 42   /* Number of distance codes */
#define ND2CODES 14  /* Number of distance codes for length==2 */
#define ND3CODES 28  /* Number of distance codes for length==3 */
#define MIN_LZ_CODES (NLLCODES+NDCODES+ND2CODES)
#define LONGMATCHBITS 15  /*extra bits for long match*/
#define LONGMATCHMASK ((1<<LONGMATCHBITS)-1)
#define LONGMATCHCODE (NLLCODES-2)
#define MMCODE (NLLCODES-1) /*multimedia code*/
#define LLTTBITS 9
#define DTTBITS 7
#define LLTTSIZE (1<<LLTTBITS)
#define DTTSIZE (1<<DTTBITS)
#define MAX_MM_CODES 1024

// BWT
#define NCODES 258
#define WINDOW 50
#define BWTABLES 6
#define BWTTBITS 9
#define BWTTSIZE (1<<BWTTBITS)

#define MAX_NCODES NLLCODES
#define MAXCODELEN 16
#define NLENCODES (MAXCODELEN+5) /* no. of code length codes */
#define ZRUN (MAXCODELEN+1) /* run of zeros */
#define DZRUN (MAXCODELEN+3)/* run of delta-zeros*/
#define HC_MCL 14    /* max code length for storing Huffman codes */
#define HCTTBITS 6
#define HCTTSIZE (1<<HCTTBITS)

#define USEDBITS(n) {bitpos-=n;bitbuf>>=n;}


#include <stdlib.h>
#include <string.h>

#define IMP_MAX_IMAGE 0x40000000UL
#define IMP_SIG_VAL   0x0A504D49UL

extern "C" {
struct ImpBfCtx { unsigned int P[18]; unsigned int S[4][256]; };
void Blowfish_Init(ImpBfCtx* Ctx, unsigned char* Key, int KeyLen);
void Blowfish_Decrypt(ImpBfCtx* Ctx, unsigned int* xl, unsigned int* xr);
}

static unsigned short imp_rd16(const unsigned char* p)
{
	return (unsigned short)(p[0] | ((unsigned short)p[1] << 8));
}
static unsigned long imp_rd32(const unsigned char* p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8)
	     | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}
static void imp_wr16(unsigned char* p, unsigned short v)
{
	p[0] = (unsigned char)(v & 0xff);
	p[1] = (unsigned char)((v >> 8) & 0xff);
}
static void imp_wr32(unsigned char* p, unsigned long v)
{
	p[0] = (unsigned char)(v & 0xff);
	p[1] = (unsigned char)((v >> 8) & 0xff);
	p[2] = (unsigned char)((v >> 16) & 0xff);
	p[3] = (unsigned char)((v >> 24) & 0xff);
}
static unsigned long imp_be32(const unsigned char* p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16)
	     | ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}
static void imp_wrbe32(unsigned char* p, unsigned long v)
{
	p[0] = (unsigned char)((v >> 24) & 0xff);
	p[1] = (unsigned char)((v >> 16) & 0xff);
	p[2] = (unsigned char)((v >> 8) & 0xff);
	p[3] = (unsigned char)(v & 0xff);
}

static bool imp_read_file(const char* path, FILE* use_file,
                          unsigned char** outp, unsigned long* outlen)
{
	FILE* f = use_file;
	bool own = false;
	long sz;
	unsigned long need, done;
	unsigned char* buf;
	if( !outp || !outlen ) return false;
	*outp = NULL; *outlen = 0;
	if( !f )
	{
		if( !path ) return false;
		f = ::fopen(path, "rb");
		if( !f ) return false;
		own = true;
	}
	if( fseek(f, 0, SEEK_END) != 0 ) { if( own ) fclose(f); return false; }
	sz = ftell(f);
	if( sz < 0 || (unsigned long)sz > IMP_MAX_IMAGE )
	{
		if( own ) fclose(f);
		return false;
	}
	if( fseek(f, 0, SEEK_SET) != 0 ) { if( own ) fclose(f); return false; }
	need = (unsigned long)sz;
	buf = (unsigned char*)malloc(need ? (size_t)need : 1);
	if( !buf ) { if( own ) fclose(f); return false; }
	done = 0;
	while( done < need )
	{
		size_t want = (size_t)(need - done);
		size_t got = fread(buf + done, 1, want, f);
		if( got == 0 ) { free(buf); if( own ) fclose(f); return false; }
		done += (unsigned long)got;
	}
	if( own ) fclose(f);
	*outp = buf; *outlen = need;
	return true;
}

static bool imp_append(unsigned char** buf, unsigned long* len,
                       unsigned long* cap, const unsigned char* src,
                       unsigned long n)
{
	unsigned long need, nc;
	unsigned char* p;
	if( n == 0 ) return true;
	if( *len > IMP_MAX_IMAGE - n ) return false;
	need = *len + n;
	if( need > *cap )
	{
		nc = *cap ? *cap : 65536UL;
		while( nc < need )
		{
			if( nc > IMP_MAX_IMAGE / 2 ) { nc = IMP_MAX_IMAGE; break; }
			nc *= 2;
		}
		if( nc < need ) return false;
		p = (unsigned char*)realloc(*buf, (size_t)nc);
		if( !p ) return false;
		*buf = p; *cap = nc;
	}
	memcpy(*buf + *len, src, (size_t)n);
	*len = need;
	return true;
}

static bool imp_volume_path(const char* path, unsigned long volnum,
                            char* out, unsigned long outsz)
{
	unsigned long len, base, cut, i;
	int sl;
	char suf[8];
	if( !path || !out || outsz == 0 || volnum > 999UL ) return false;
	len = (unsigned long)strlen(path);
	base = 0;
	for( i = 0; i < len; i++ )
		if( path[i] == '\\' || path[i] == '/' ) base = i + 1;
	cut = len;
	for( i = len; i > base; i-- )
		if( path[i - 1] == '.' ) { cut = i - 1; break; }
	sl = 0;
	if( volnum <= 99UL )
	{
		suf[sl++] = '.'; suf[sl++] = 'i';
		suf[sl++] = (char)('0' + (int)((volnum / 10) % 10));
		suf[sl++] = (char)('0' + (int)(volnum % 10));
	}
	else
	{
		suf[sl++] = '.';
		suf[sl++] = (char)('0' + (int)((volnum / 100) % 10));
		suf[sl++] = (char)('0' + (int)((volnum / 10) % 10));
		suf[sl++] = (char)('0' + (int)(volnum % 10));
	}
	if( cut + (unsigned long)sl >= outsz ) return false;
	memcpy(out, path, (size_t)cut);
	memcpy(out + cut, suf, (size_t)sl);
	out[cut + (unsigned long)sl] = 0;
	return true;
}

static void imp_bf_decrypt(ImpBfCtx* bf, unsigned char* data,
                           unsigned long len, int mode)
{
	unsigned long off;
	int ecb = mode & 1;
	int le = (mode >> 1) & 1;
	unsigned char prev[8] = { 0,0,0,0,0,0,0,0 };
	for( off = 0; off + 8 <= len; off += 8 )
	{
		unsigned char ct[8];
		unsigned int l, r;
		int k;
		memcpy(ct, data + off, 8);
		if( le )
		{
			l = (unsigned int)imp_rd32(data + off);
			r = (unsigned int)imp_rd32(data + off + 4);
		}
		else
		{
			l = (unsigned int)imp_be32(data + off);
			r = (unsigned int)imp_be32(data + off + 4);
		}
		Blowfish_Decrypt(bf, &l, &r);
		if( le )
		{
			imp_wr32(data + off, (unsigned long)l);
			imp_wr32(data + off + 4, (unsigned long)r);
		}
		else
		{
			imp_wrbe32(data + off, (unsigned long)l);
			imp_wrbe32(data + off + 4, (unsigned long)r);
		}
		if( !ecb )
			for( k = 0; k < 8; k++ ) data[off + k] ^= prev[k];
		memcpy(prev, ct, 8);
	}
}

//////////////////////////////////////////////////////////////

bool CImpTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	unsigned long off;
	(void)fname;
//--------------------------------------------------------------------//

	// 小さすぎ
	if( siz<IMP_HEADER_SIZE )
		return false;

	// IMPならCRCチェック
	// EXEならヘッダ探し
	return findHeader( hdr, siz, &off );
}

bool CImpTool::Extract( const char* fname,const char* ddir )
{
	FILE* in;
	char outname[MAX_PATH], *name;
	IMP_DIR_ENTRY dirent;
	unsigned long ent;
	bool ret = true;
	(void)ddir;

	in = fopen(fname,"rb");
	if( in==NULL )return false;
	if( !ReadImpHead(in,fname) )
		{fclose(in);imp=NULL;return false;}
	fclose(in);imp=NULL;

	if( IsEncrypted() && !IsDecrypted() )
	{
		bool ok = false;
		char* arg = GetPasswordArg();
		int tries;
		for( tries=0; tries<3 && !ok; tries++ )
		{
			char* pw = GetPassword();
			if( !pw || !*pw ) break;
			if( DecryptImage(pw) ) { ok = true; break; }
			if( arg ) break;
		}
		if( !ok ) { CloseImp(); return false; }
	}

	g_blockbuffer=0;g_prevfpos=0xffffffffUL;
	dirbufsrc = dirbufend = dirbuf;
	imagepos = 0;

	for( ent=0; ent!=ih.direntries; ent++ )
	{
		if( !get_dir_entry(&dirent,outname) )
			{ ret=false; break; }

		if( m_Endflg ) { CloseImp(); return true; }
		if (m_Endflg) return true;//追加 By Bonty
		if (!CheckStr(outname))//追加 By Bonty
			continue;

		name = kiutil::pathMake( outname );
		if( !name || !*name ) continue;
		if( dirent.flags&DFLAG_DIR )
		{
			if( !kiutil::m_nodir ) CreateDirectory( name, NULL );
			continue;
		}
		out = fopen( name,"wb" );
		if( !out ) continue;

		{
			int rc = decomp( out, dirent.fpos,
				dirent.unitpos, dirent.esize, dirent.flags );
			fclose( out );
			out = NULL;
			if( rc!=0 || g_crc!=dirent.crc )
			{
				DeleteFile( name );
				ret = false;
				break;
			}
		}

		kiutil::timeSet( name,(WORD)(dirent.mdate),(WORD)dirent.mtime );
		{
			DWORD fattrs = 0;
			if (dirent.attrib & _A_ARCH)   fattrs |= FILE_ATTRIBUTE_ARCHIVE;
			if (dirent.attrib & _A_HIDDEN) fattrs |= FILE_ATTRIBUTE_HIDDEN;
			if (dirent.attrib & _A_RDONLY) fattrs |= FILE_ATTRIBUTE_READONLY;
			if (dirent.attrib & _A_SUBDIR) fattrs |= FILE_ATTRIBUTE_DIRECTORY;
			if (dirent.attrib & _A_SYSTEM) fattrs |= FILE_ATTRIBUTE_SYSTEM;
			SetFileAttributes( name, fattrs );
		}
	}

	CloseImp();
	return ret;
}

/********************************/
static const int g_ncodes[3]={NDCODES,ND2CODES,ND3CODES},
				 g_ncoffset[3]={NLLCODES,NLLCODES+NDCODES,NLLCODES+NDCODES+ND2CODES};
static const unsigned long g_overlaps[3][8]=
   {{32768,65536,73728,98304,122880,147456,172032,196608}, /*normal*/
    {32768,65536,73728,98304,122880,147456,172032,196608}, /*normal*/
    {32768,131072,196608,262144,327680,393216,458752,524288}}; /*best*/

bool CImpTool::ReadImpHead( FILE* input, const char* path )
{
	unsigned char* raw = NULL;
	unsigned long rawlen = 0;
	unsigned long off = 0;
	CloseImp();
	if( !input ) return false;

	// ヘッダ分読む
	if( !imp_read_file(NULL, input, &raw, &rawlen) )
		return false;
	image = raw; imagesize = rawlen; imagepos = 0;

	// IMPならCRCチェック
	// EXEならヘッダ探し
	if( !findHeader(image, imagesize, &off) )
		{ CloseImp(); return false; }
	m_header_off = off; g_exesize = off;
	if( !parseHeader() )
		{ CloseImp(); return false; }
	if( ih.flags & HFLAG_MULTIVOL )
	{
		if( !(ih.flags & HFLAG_LASTVOL) )
			{ CloseImp(); return false; }
		if( !joinVolumes(path, off) )
			{ CloseImp(); return false; }
		if( !parseHeader() )
			{ CloseImp(); return false; }
		m_header_off = 0; g_exesize = 0; off = 0;
	}

	// でなけりゃ失敗
	// 読む
	if( ih.flags & HFLAG_BLOWFISH )
	{
		m_encrypted = true; m_decrypted = false;
		if( !prepareEncrypted() )
			{ CloseImp(); return false; }
		dirfpos = 0;
	}
	else
	{
		m_encrypted = false; m_decrypted = true;
		dirfpos = ih.diroffset + g_exesize;
	}
	imagepos = 0;
	return true;
}

void CImpTool::CloseImp()
{
	if( image ) { free(image); image = NULL; }
	imagesize = 0; imagepos = 0; m_header_off = 0; g_exesize = 0;
	if( encbackup ) { free(encbackup); encbackup = NULL; }
	encstart = 0; enclen = 0;
	if( g_blockbuffer ) { delete [] g_blockbuffer; g_blockbuffer = NULL; }
	g_exmemory = 0; g_prevfpos = 0xffffffffUL; g_mmptr = 0;
	g_blockstart = 0; g_blocksize = 0; g_unitoffset = 0;
	g_exlast = 0; g_exprev = 0; g_exerror = 0; g_e8extra = 0;
	m_encrypted = false; m_decrypted = false; m_dataonly = false;
	dirbufsrc = dirbufend = dirbuf; dirfpos = 0;
}

bool CImpTool::findHeader(const unsigned char* data, unsigned long size, unsigned long* off)
{
	unsigned long lim, i;
	if( !data || !off || size < IMP_HEADER_SIZE ) return false;
	lim = (size < 32768UL) ? size : 32768UL;
	for( i = 0; i + 4 <= lim; i++ )
	{
		if( data[i] == 'I' && data[i+1] == 'M' &&
		    data[i+2] == 'P' && data[i+3] == '\n' )
		{
			if( i + IMP_HEADER_SIZE <= size && HeaderCheck(data + i) )
			{
				*off = i;
				return true;
			}
		}
	}
	return false;
}

bool CImpTool::parseHeader()
{
	unsigned long ho = m_header_off;
	const unsigned char* p;
	if( !image || ho > imagesize || imagesize - ho < IMP_HEADER_SIZE )
		return false;
	p = image + ho;
	ih.sig = imp_rd32(p);
	if( ih.sig != IMP_SIG_VAL ) return false;
	ih.diroffset = imp_rd32(p + 4);
	ih.direntries = imp_rd32(p + 8);
	ih.ecoffset = imp_rd32(p + 12);
	ih.cmoffset = imp_rd32(p + 16);
	ih.length = imp_rd32(p + 20);
	ih.csize = imp_rd32(p + 24);
	ih.mvsig = imp_rd16(p + 28);
	ih.disk = imp_rd16(p + 30);
	ih.dirdisk = imp_rd16(p + 32);
	ih.cmdisk = imp_rd16(p + 34);
	ih.ecdisk = imp_rd16(p + 36);
	ih.flags = imp_rd16(p + 38);
	ih.crc = imp_rd16(p + 40);
	return true;
}

void CImpTool::HeaderSetCrc(unsigned char* p)
{
	unsigned short c;
	imp_wr16(p + 40, 0);
	c = (unsigned short)((~calc_crc(p, IMP_HEADER_SIZE, 0xffffffffUL)) & 0xffffUL);
	imp_wr16(p + 40, c);
}

bool CImpTool::joinVolumes(const char* path, unsigned long header_off)
{
	unsigned long hdiroff, hcmoff, hecoff, prev_sum;
	unsigned long lastdisk, d;
	unsigned long vlen = 0, vcap = 0;
	unsigned char* virt = NULL;
	unsigned long ho = header_off;
	unsigned short flags;
	if( !image || ho > imagesize || imagesize - ho < IMP_HEADER_SIZE )
		return false;
	hdiroff = imp_rd32(image + ho + 4);
	hcmoff = imp_rd32(image + ho + 16);
	hecoff = imp_rd32(image + ho + 12);
	flags = imp_rd16(image + ho + 38);
	lastdisk = imp_rd16(image + ho + 30);
	if( hdiroff < IMP_HEADER_SIZE || ho + hdiroff > imagesize || lastdisk > 999UL )
		return false;
	if( !imp_append(&virt, &vlen, &vcap, image + ho, IMP_HEADER_SIZE) )
		return false;
	prev_sum = 0;
	for( d = 0; d < lastdisk; d++ )
	{
		char vp[MAX_PATH];
		unsigned char* vb = NULL;
		unsigned long vblen = 0;
		if( !imp_volume_path(path, d + 1, vp, sizeof(vp)) )
			{ free(virt); return false; }
		if( !imp_read_file(vp, NULL, &vb, &vblen) )
			{ free(virt); return false; }
		if( vblen < IMP_HEADER_SIZE || imp_rd32(vb) != IMP_SIG_VAL ||
		    !HeaderCheck(vb) )
		{
			free(vb); free(virt); return false;
		}
		if( !imp_append(&virt, &vlen, &vcap, vb + IMP_HEADER_SIZE,
		                vblen - IMP_HEADER_SIZE) )
		{
			free(vb); free(virt); return false;
		}
		prev_sum += vblen - IMP_HEADER_SIZE;
		free(vb);
	}
	if( !imp_append(&virt, &vlen, &vcap, image + ho + IMP_HEADER_SIZE,
	                hdiroff - IMP_HEADER_SIZE) ||
	    !imp_append(&virt, &vlen, &vcap, image + ho + hdiroff,
	                imagesize - ho - hdiroff) )
	{
		free(virt); return false;
	}
	imp_wr32(virt + 4, hdiroff + prev_sum);
	if( hcmoff ) imp_wr32(virt + 16, hcmoff + prev_sum);
	if( hecoff ) imp_wr32(virt + 12, hecoff + prev_sum);
	imp_wr32(virt + 20, vlen);
	imp_wr16(virt + 38, (unsigned short)(flags & ~(HFLAG_MULTIVOL | HFLAG_LASTVOL)));
	HeaderSetCrc(virt);
	free(image);
	image = virt; imagesize = vlen; m_header_off = 0; g_exesize = 0;
	return true;
}

bool CImpTool::prepareEncrypted()
{
	unsigned long ho = m_header_off;
	unsigned long base_sz, tail_start, tail_len, rawdir, rawentries;
	unsigned long crypt_len;
	unsigned long flags;
	if( !image || ho > imagesize || imagesize - ho < IMP_HEADER_SIZE )
		return false;
	base_sz = imagesize - ho;
	tail_start = ho + IMP_HEADER_SIZE;
	tail_len = imagesize - tail_start;
	rawdir = imp_rd32(image + ho + 4);
	rawentries = imp_rd32(image + ho + 8);
	flags = imp_rd16(image + ho + 38);
	(void)flags;
	m_dataonly = false;
	encstart = tail_start;
	crypt_len = tail_len;
	if( rawentries > 0 && rawdir >= IMP_HEADER_SIZE &&
	    rawdir <= base_sz && base_sz - rawdir >= 6 &&
	    memcmp(image + ho + rawdir, "IMPDE\0", 6) == 0 )
	{
		m_dataonly = true;
		crypt_len = rawdir - IMP_HEADER_SIZE;
		if( crypt_len > tail_len ) crypt_len = tail_len;
	}
	if( !m_dataonly && (tail_len & 7UL) )
		return false;
	enclen = crypt_len;
	encbackup = NULL;
	if( enclen )
	{
		encbackup = (unsigned char*)malloc((size_t)enclen);
		if( !encbackup ) return false;
		memcpy(encbackup, image + encstart, (size_t)enclen);
	}
	return true;
}

bool CImpTool::encryptedLooksValid()
{
	unsigned long ho = m_header_off;
	const unsigned char* hdr;
	unsigned long base_sz, diroff, dirs, cmoff, len;
	if( !image || ho > imagesize || imagesize - ho < IMP_HEADER_SIZE )
		return false;
	hdr = image + ho;
	base_sz = imagesize - ho;
	diroff = imp_rd32(hdr + 4);
	dirs = imp_rd32(hdr + 8);
	cmoff = imp_rd32(hdr + 16);
	len = imp_rd32(hdr + 20);
	if( len < IMP_HEADER_SIZE || len > base_sz ) return false;
	if( m_dataonly )
	{
		unsigned long dcsize = imp_rd32(hdr + 24);
		if( dcsize == 0 ) return true;
		if( base_sz >= IMP_HEADER_SIZE + 6 &&
		    memcmp(image + ho + IMP_HEADER_SIZE, "IMPLH\0", 6) == 0 )
			return true;
		return false;
	}
	if( dirs )
	{
		if( diroff > base_sz || base_sz - diroff < 6 ) return false;
		if( memcmp(image + ho + diroff, "IMPDE\0", 6) != 0 ) return false;
	}
	else if( cmoff )
	{
		unsigned short clen, ccrc;
		unsigned long crc;
		if( cmoff > base_sz || base_sz - cmoff < 4 ) return false;
		clen = imp_rd16(image + ho + cmoff);
		ccrc = imp_rd16(image + ho + cmoff + 2);
		if( clen > 4095 ) return false;
		if( base_sz - cmoff - 4 < clen ) return false;
		crc = (~calc_crc(image + ho + cmoff + 4, clen, 0xffffffffUL)) & 0xffffUL;
		if( (unsigned short)crc != ccrc ) return false;
	}
	return true;
}

bool CImpTool::DecryptImage( const char* password )
{
	unsigned long klen, ho, hlen;
	ImpBfCtx* bf;
	int mode;
	bool ok = false;
	if( !m_encrypted ) return true;
	if( m_decrypted ) return true;
	if( !password || !*password ) return false;
	klen = (unsigned long)strlen(password);
	if( klen == 0 || klen > 56UL ) return false;
	bf = (ImpBfCtx*)malloc(sizeof(ImpBfCtx));
	if( !bf ) return false;
	Blowfish_Init(bf, (unsigned char*)password, (int)klen);
	for( mode = 0; mode < 4 && !ok; mode++ )
	{
		if( enclen ) memcpy(image + encstart, encbackup, (size_t)enclen);
		imp_bf_decrypt(bf, image + encstart, enclen, mode);
		if( encryptedLooksValid() ) ok = true;
	}
	if( !ok )
	{
		if( enclen ) memcpy(image + encstart, encbackup, (size_t)enclen);
		free(bf);
		return false;
	}
	free(bf);
	ho = m_header_off;
	hlen = imp_rd32(image + ho + 20);
	if( hlen >= IMP_HEADER_SIZE && ho + hlen <= imagesize )
		imagesize = ho + hlen;
	imp_wr16(image + ho + 38,
		(unsigned short)(imp_rd16(image + ho + 38) & ~HFLAG_BLOWFISH));
	HeaderSetCrc(image + ho);
	if( !parseHeader() ) return false;
	m_decrypted = true;
	if( encbackup ) { free(encbackup); encbackup = NULL; }
	encstart = 0; enclen = 0;
	dirfpos = ih.diroffset + g_exesize;
	return true;
}

bool CImpTool::HeaderCheck(const unsigned char* p)
{
	const unsigned char dm[2]={0,0};
	DWORD crc=0xffffffff;

	crc = calc_crc( p,40,crc );
	crc = calc_crc( dm,2,crc );

	return ((~crc)&0xffff) == (unsigned)(p[40]|(p[41]<<8));
}

bool CImpTool::dir_read(unsigned char* dst, unsigned long n)
{
	while( n )
	{
		unsigned long avail, take;
		if( dirbufsrc >= dirbufend )
		{
			if( !extract_dir() ) return false;
			if( dirbufsrc >= dirbufend ) return false;
		}
		avail = (unsigned long)(dirbufend - dirbufsrc);
		take = (avail < n) ? avail : n;
		memcpy(dst, dirbufsrc, (size_t)take);
		dirbufsrc += take;
		dst += take;
		n -= take;
	}
	return true;
}

bool CImpTool::get_dir_entry( IMP_DIR_ENTRY *pdirent,char *name )
{
	unsigned char eh[IMP_DIR_ENTRY_SIZE];
	unsigned char hc[IMP_DIR_ENTRY_SIZE];
	unsigned char tmp[256];
	unsigned long crc, rest;
	if( !dir_read(eh, IMP_DIR_ENTRY_SIZE) )
		return false;
	pdirent->ver = imp_rd16(eh);
	pdirent->disk = imp_rd16(eh + 2);
	pdirent->fpos = imp_rd32(eh + 4);
	pdirent->attrib = imp_rd16(eh + 8);
	pdirent->commlen = eh[10];
	pdirent->flags = eh[11];
	pdirent->unitpos = imp_rd32(eh + 12);
	pdirent->esize = imp_rd32(eh + 16);
	pdirent->crc = imp_rd32(eh + 20);
	pdirent->extra = imp_rd16(eh + 24);
	pdirent->namelen = imp_rd16(eh + 26);
	pdirent->ctime = imp_rd16(eh + 28);
	pdirent->cdate = imp_rd16(eh + 30);
	pdirent->mtime = imp_rd16(eh + 32);
	pdirent->mdate = imp_rd16(eh + 34);
	pdirent->entcrc = imp_rd16(eh + 36);
	if( (pdirent->ver & 0xfff) > 0x10A )
		return false;
	if( pdirent->namelen == 0 || pdirent->namelen >= MAX_PATH )
		return false;
	memcpy(hc, eh, IMP_DIR_ENTRY_SIZE);
	hc[36] = hc[37] = 0;
	crc = calc_crc(hc, IMP_DIR_ENTRY_SIZE, 0xffffffffUL);
	if( !dir_read((unsigned char*)name, (unsigned long)pdirent->namelen) )
		return false;
	name[pdirent->namelen] = 0;
	crc = calc_crc((unsigned char*)name, (unsigned long)pdirent->namelen, crc);
	rest = (unsigned long)pdirent->commlen + (unsigned long)pdirent->extra;
	while( rest )
	{
		unsigned long take = (rest > sizeof(tmp)) ? (unsigned long)sizeof(tmp) : rest;
		if( !dir_read(tmp, take) ) return false;
		crc = calc_crc(tmp, take, crc);
		rest -= take;
	}
	if( ((~crc) & 0xffffUL) != (unsigned long)pdirent->entcrc )
		return false;
	for( char* p = name; *p; p = CharNext(p) )
		if( *p == '/' ) *p = '\\';
	return true;
}

bool CImpTool::extract_dir()
{
	int i, method;
	unsigned long csize, exsize, fpos;
	static const unsigned char dirsig[] = { 0x49,0x4D,0x50,0x44,0x45,0 };
	fpos = imagepos;
	if( !image || dirfpos > imagesize || imagesize - dirfpos < 12 )
		return false;
	if( memcmp(image + dirfpos, dirsig, 6) != 0 )
		return false;
	imagepos = dirfpos + 6;
	dirbufsrc = dirbuf;
	dirbufend = dirbuf;
	init_getbits();
	method = getbits(5) & 15;
	USEDBITS(5);
	if( method > METHOD_LZ77 ) { imagepos = fpos; return false; }
	exsize = getbits(20) & ((1L << 20) - 1);
	USEDBITS(20);
	if( exsize > 8192 ) { imagepos = fpos; return false; }
	csize = getbits(20) & ((1L << 20) - 1);
	USEDBITS(20);
	if( csize < 6 || dirfpos + 6 + csize > imagesize )
		{ imagepos = fpos; return false; }
	if( method == METHOD_LZ77 )
	{
		USEDBITS(5);
		i = expand_lz((unsigned char*)dirbuf, 0, exsize, 0);
	}
	else
	{
		i = unstore((unsigned char*)dirbuf, exsize);
		if( (unsigned long)i != exsize ) i = -1;
	}
	dirfpos += 6 + csize;
	imagepos = fpos;
	if( i < 0 ) return false;
	dirbufend = dirbuf + i;
	return true;
}

void CImpTool::init_getbits()
{
	dcsrc=dcend=dcbuffer;
	bitpos=0;
	bitbuf=0;
}

unsigned long CImpTool::getbits(int nbits)
{
	if( nbits > bitpos )
		while( bitpos < 25 )
		{
			if( dcsrc >= dcend )
			{
				unsigned long remain = (imagepos < imagesize) ? (imagesize - imagepos) : 0;
				unsigned long n = (remain > sizeof(dcbuffer)) ? (unsigned long)sizeof(dcbuffer) : remain;
				dcsrc = dcbuffer;
				if( n )
				{
					memcpy(dcbuffer, image + imagepos, (size_t)n);
					imagepos += n;
				}
				dcend = dcbuffer + n;
				if( dcsrc >= dcend )
				{
					dcbuffer[0] = 0;
					dcsrc = dcbuffer;
					dcend = dcbuffer + 1;
				}
			}
			bitbuf += ((unsigned long)(unsigned char)(*dcsrc++)) << bitpos;
			bitpos += 8;
		}
	return bitbuf;
}

int CImpTool::unstore(unsigned char *output,int size)
{
	long back, base, pos;
	unsigned long want;
	if( size <= 0 ) return 0;
	back = (long)(dcsrc - dcend) - (long)(bitpos >> 3);
	base = (long)imagepos;
	pos = base + back;
	if( !image || pos < 0 || (unsigned long)pos > imagesize ) return 0;
	want = (unsigned long)size;
	if( want > imagesize - (unsigned long)pos )
		want = imagesize - (unsigned long)pos;
	if( want ) memcpy(output, image + (unsigned long)pos, (size_t)want);
	imagepos = (unsigned long)pos + want;
	return (int)want;
}

int CImpTool::decomp( FILE *outfile,unsigned long fpos,unsigned long unitpos,unsigned long togo,unsigned char flags)
{
	unsigned char lhbuf[LOCAL_HEADER_SIZE];
	unsigned short namelen;
	int i,lhptr,nameptr;
	unsigned long method,level,ovlevel;
	int nread,written;
	unsigned long overlap,e8offset,srcsize,block_csize;
	unsigned char *blocksrc;
 
	if(!togo){g_crc=0;return 0;}
	g_crc=0xFFFFFFFF;
	g_e8extra=0;
	srcsize=togo;
	e8offset=0;
	g_exlast=0;
	lhptr=0;nameptr=0;
	g_e8t=0;
	if(flags&DFLAG_E8SHORT)g_e8t=2;
	else if(flags&DFLAG_E8LONG)g_e8t=4;
	fpos+=6+g_exesize;
	if(fpos!=g_prevfpos || unitpos<g_unitoffset)
	{
		g_blockstart=0;
		g_blocksize=0;
		g_exlast=0;
		g_exprev=0;
		g_unitoffset=0;
		g_exerror=0;
		g_mmptr=0;
		g_prevfpos=fpos;
		if(fpos>imagesize)return -3;
		imagepos=fpos;
		if(g_blockbuffer){delete [] g_blockbuffer;g_blockbuffer=NULL;}
	}

	while(togo)
	{
		if(g_exerror)return -3;
		if(unitpos<g_unitoffset+g_blocksize)
		{
			blocksrc=g_blockbuffer+g_blockstart+unitpos-g_unitoffset;
			nread=g_blocksize-(unitpos-g_unitoffset);
			if(lhptr<LOCAL_HEADER_SIZE)
			{
				i=LOCAL_HEADER_SIZE-lhptr;
				if(i>nread)i=nread;
				memcpy(lhbuf+lhptr,blocksrc,i);
				lhptr+=i;
				unitpos+=i;
				nread-=i;
				if(lhptr<LOCAL_HEADER_SIZE)continue;
			}
			namelen=lhbuf[4]+(lhbuf[5]<<8);
			if(nameptr<namelen)
			{
				i=namelen-nameptr;
				if(i>nread)i=nread;
				nameptr+=i;
				unitpos+=i;
				continue;
			}
			if((unsigned)nread>togo)nread=togo;
			if(!g_e8t)
			{
				g_crc=calc_crc(blocksrc,nread,g_crc);
				written=fwrite(blocksrc,1,nread,outfile);
				if(written!=nread)return -3;
			}
			else
			{
				i=e8ut_crc_write(outfile,blocksrc,nread,e8offset,srcsize,(unsigned)nread==togo);
				if(i<0)return i;
				written=nread;
				e8offset+=nread;
			}
			togo-=nread;
			unitpos+=nread;
		}
		if(togo)
		{
			g_exerror=1;
			if(g_exlast)return -3;
			g_blockstart+=g_blocksize;
			g_unitoffset+=g_blocksize;
			fpos=imagepos;
			if(fpos>imagesize)return -3;
			init_getbits();
			method=getbits(4)&15;
			USEDBITS(4);
			if(method>METHOD_LZ77_MM)return -3;
			g_exlast=(unsigned char)getbits(1)&1;
			USEDBITS(1);
			g_blocksize=getbits(20)&((1L<<20)-1);
			USEDBITS(20);
			block_csize=getbits(20)&((1L<<20)-1);
			USEDBITS(20);
			if(block_csize<6 || fpos>imagesize || block_csize>imagesize-fpos)return -3;
			if(!g_blockbuffer)
			{
				g_exmemory=g_blocksize+512;
				g_blockbuffer=new unsigned char[g_exmemory];
			}
			if(method==METHOD_LZ77 || method==METHOD_LZ77_MM)
			{
				if(g_exprev)
				{
					level=getbits(2)&3;
					USEDBITS(2);
					if(level>2)return -3;
					ovlevel=getbits(3)&7;
					USEDBITS(3);
					overlap=g_overlaps[level][ovlevel];
					redo_mm(overlap);
					if(g_blockstart>overlap)
					{
						memmove(g_blockbuffer,g_blockbuffer+g_blockstart-overlap,overlap);
						g_blockstart=overlap;
					}
					if(g_blocksize+g_blockstart>g_exmemory)
					{
						unsigned long old_ex = g_exmemory;
						unsigned long new_ex = g_blocksize+g_blockstart+512;
						unsigned char *t = new unsigned char[new_ex];
						if(old_ex) memcpy(t,g_blockbuffer,old_ex);
						delete [] g_blockbuffer;
						g_blockbuffer=t;
						g_exmemory=new_ex;
					}
				}
				else USEDBITS(5);
				written=expand_lz(g_blockbuffer,g_blockstart,g_blocksize,1);
				if(written<0)return written;
				if((unsigned long)written<g_blocksize){g_blocksize=(unsigned long)written;g_exlast=1;}
			}
			else
			{
				if(g_blocksize+g_blockstart>g_exmemory)
				{
					unsigned long old_ex = g_exmemory;
					unsigned long new_ex = g_blocksize+g_blockstart+512;
					unsigned char *t = new unsigned char[new_ex];
					if(old_ex) memcpy(t,g_blockbuffer,old_ex);
					delete [] g_blockbuffer;
					g_blockbuffer=t;
					g_exmemory=new_ex;
				}
				if(!g_exlast)
				{
					overlap=524288-g_blocksize;
					if((int)overlap<0)overlap=0;
					else if(overlap>g_exmemory-g_blocksize)overlap=g_exmemory-g_blocksize;
					redo_mm(overlap);
					if(g_blockstart>overlap)
					{
						memmove(g_blockbuffer,g_blockbuffer+g_blockstart-overlap,overlap);
						g_blockstart=overlap;
					}
				}
				else g_blockstart=0;
				g_mmptr=0;
				if(method==METHOD_BWT)
				{
					i=expand_bwt(g_blockbuffer+g_blockstart,g_blocksize);
					if(i<0)return i;
				}
				else
				{
					i=unstore(g_blockbuffer+g_blockstart,g_blocksize);
					if(i<0)return i;
					if((unsigned long)i<g_blocksize){g_blocksize=(unsigned long)i;g_exlast=1;}
				}
			}
			imagepos=fpos+block_csize;
			g_exerror=0;
			g_exprev=1;
		}
	}
	g_crc=~g_crc;
	return 0;
}

int CImpTool::expand_bwt(unsigned char *output, int exsize)
{
/*
 int count[257];
 unsigned char hclengths[BWTABLES][NCODES];
 unsigned long huffcodes[NCODES];
 int ttable[BWTABLES][BWTTSIZE];
 int hdchain[BWTABLES][NCODES][2];
 unsigned char mtf[256],treemtf[BWTABLES];
 unsigned long *links;
 unsigned char *dest,*output_end;
 int i,treenum,code,codes,numtrees;
 int rptbase,rpt,link,start;
 unsigned long hcode;
 unsigned char rc;
 
 rc=(unsigned char)getbits(8)&0xFF;
 USEDBITS(8);
 numtrees=getbits(3)&7;
 USEDBITS(3);
 if(numtrees<1)return -3;
 for(treenum=0;treenum<numtrees;treenum++)
  {
   i=load_hcodes(hclengths[treenum],NCODES,1,0);
   if(i<0)return i;
   make_codes(huffcodes,hclengths[treenum],NCODES);
   make_decode_tables(ttable[treenum],hdchain[treenum],huffcodes,hclengths[treenum],BWTTBITS,NCODES);
  }
 bitpos&=~7;
 for(i=0;i<256;i++)mtf[i]=i;
 for(i=0;i<BWTABLES;i++)treemtf[i]=i;
 memset(count,0,sizeof(count));
 rptbase=1;codes=WINDOW;
 dest=output;
 output_end=output+exsize+1;
 start=0; //prevent crash from invalid data
 while(dest<output_end)
  {
   if(codes==WINDOW)
    {
     hcode=getbits(numtrees);
     code=0;
     while(hcode&1){hcode>>=1;code++;}
     if(code>=numtrees)return -3;
     USEDBITS(code+1);
     treenum=treemtf[code];
     if(code)
      {
       for(;code;code--)treemtf[code]=treemtf[code-1];
       treemtf[0]=treenum;
      }
     codes=0;
     continue;
    }
   codes++;
   hcode=getbits(BWTTBITS)&(BWTTSIZE-1);
   code=ttable[treenum][hcode];
   if(code<0)
    {
     if(code==-MAX_NCODES)return -3;
     hcode=getbits(MAXCODELEN)>>BWTTBITS;
     code=-code;
     do
      {
       code=hdchain[treenum][code][hcode&1];
       hcode>>=1;
      }
     while(code>0);
     if(code==-MAX_NCODES)return -3;
     code=-code;
    }
   USEDBITS(hclengths[treenum][code]);
   if(code<2)
    {
     rpt=rptbase<<code;
     if(dest+rpt>output_end)rpt=output_end-dest;
     i=mtf[0];
     count[i+1]+=rpt;
     if(rpt){ memset(dest,i,(size_t)rpt); dest+=rpt; }
     rptbase<<=1;
    }
   else if(code<257)
    {
     i=mtf[--code];
     *dest++=i;
     if(code)memmove(mtf+1,mtf,(size_t)code);
     mtf[0]=i;
     count[i+1]++;
     rptbase=1;
    }
   else
    {
     start=dest-output;
     dest++;
     rptbase=1;
    }
  }
 count[0]=1;
 for(i=1;i<256;i++)count[i]+=count[i-1];
 links=new unsigned long[exsize+1];
 for(link=0;link<=exsize;link++)
   if(link!=start)links[link]=(output[link]<<24)|count[output[link]]++;
 links[start]=0;
 for(link=0,dest=output_end-2;dest>=output;dest--)
  {
   link=links[link&0xFFFFFF];
   *dest=(link>>24)+rc;
  }
 delete [] links;
 return 0;
*/

 int count[257];
 unsigned char hclengths[BWTABLES][NCODES];
 unsigned long huffcodes[NCODES];
 int ttable[BWTABLES][BWTTSIZE];
 int hdchain[BWTABLES][NCODES][2];
 unsigned char mtf[256],treemtf[BWTABLES];
 unsigned long *links;
 unsigned char *dest,*output_end;
 int i,treenum,code,codes,numtrees;
 int rptbase,rpt,link,start;
 unsigned long hcode;
 unsigned char rc;
 
 rc=(unsigned char)getbits(8)&0xFF;
 USEDBITS(8);
 numtrees=getbits(3)&7;
 USEDBITS(3);
 if(numtrees<1)return -3;
 for(treenum=0;treenum<numtrees;treenum++)
  {
   i=load_hcodes(hclengths[treenum],NCODES,1,0);
   if(i<0)return i;
   make_codes(huffcodes,hclengths[treenum],NCODES);
   make_decode_tables(ttable[treenum],hdchain[treenum],huffcodes,hclengths[treenum],BWTTBITS,NCODES);
  }
 bitbuf>>=bitpos&7;
 bitpos&=~7;
 for(i=0;i<256;i++)mtf[i]=i;
 for(i=0;i<BWTABLES;i++)treemtf[i]=i;
 memset(count,0,sizeof(count));
 rptbase=1;codes=WINDOW;
 dest=output;
 output_end=output+exsize+1;
 start=0; //prevent crash from invalid data
 while(dest<output_end)
  {
   if(codes==WINDOW)
    {
     hcode=getbits(numtrees);
     code=0;
     while(hcode&1){hcode>>=1;code++;}
     if(code>=numtrees)return -3;
     USEDBITS(code+1);
     treenum=treemtf[code];
     if(code)
      {
       for(;code;code--)treemtf[code]=treemtf[code-1];
       treemtf[0]=treenum;
      }
     codes=0;
     continue;
    }
   codes++;
   hcode=getbits(BWTTBITS)&(BWTTSIZE-1);
   code=ttable[treenum][hcode];
   if(code<0)
    {
     if(code==-MAX_NCODES)return -3;
     hcode=getbits(MAXCODELEN)>>BWTTBITS;
     code=-code;
     do
      {
       code=hdchain[treenum][code][hcode&1];
       hcode>>=1;
      }
     while(code>0);
     if(code==-MAX_NCODES)return -3;
     code=-code;
    }
   USEDBITS(hclengths[treenum][code]);
   if(code<2)
    {
     rpt=rptbase<<code;
     if(dest+rpt>output_end)rpt=output_end-dest;
     i=mtf[0];
     count[i+1]+=rpt;
     if(rpt){ memset(dest,i,(size_t)rpt); dest+=rpt; }
     rptbase<<=1;
    }
   else if(code<257)
    {
     i=mtf[--code];
     *dest++=i;
     if(code)memmove(mtf+1,mtf,(size_t)code);
     mtf[0]=i;
     count[i+1]++;
     rptbase=1;
    }
   else
    {
     start=dest-output;
     dest++;
     rptbase=1;
    }
  }
 count[0]=1;
 for(i=1;i<256;i++)count[i]+=count[i-1];
 links=new unsigned long[exsize+1];
 for(link=0;link<=exsize;link++)
   if(link!=start)links[link]=(output[link]<<24)|count[output[link]]++;
 links[start]=0;
 for(link=0,dest=output_end-2;dest>=output;dest--)
  {
   link=links[link&0xFFFFFF];
   *dest=(link>>24)+rc;
  }
 delete [] links;
 return 0;
}

int CImpTool::expand_lz(unsigned char *output, int start, int exsize, int mm)
{
 unsigned long huffcodes[MAX_NCODES];
 int llcode_table[LLTTSIZE],distcode_table[3][DTTSIZE];
 int llcode_chain[NLLCODES][2],distcode_chain[3][NDCODES][2];
 unsigned long dist_base[NDCODES-6],dist_mask[NDCODES-6];
 unsigned char dist_extra[NDCODES-6],len_base[NLLCODES-268],len_mask[NLLCODES-268],
   len_extra[NLLCODES-268];
 unsigned char *dest,*output_end;
 int i,j,treenum,code,num_dist_trees,dist_split,numcodes,numtrees;
 unsigned long len;
 unsigned long hcode,dist,last_dist,last_dist2;
 unsigned char *code_lengths,*codelen_src;

 if(mm)g_mmptr=0;
 num_dist_trees=getbits(2)&3;
 USEDBITS(2);
 if(!num_dist_trees)return -3;
 dist_split=num_dist_trees>2;
 numcodes=NLLCODES+NDCODES+ND2CODES;
 if(dist_split)numcodes+=ND3CODES;
 dest=output+start;
 output_end=dest+exsize;
 numtrees=getbits(6);
 USEDBITS(6);
 numtrees&=63;
 if(numtrees)code_lengths=new unsigned char[numcodes*numtrees];
 else code_lengths=new unsigned char[MIN_LZ_CODES];

 i=load_hcodes(code_lengths,numcodes,numtrees,start+exsize);
 if(i<0){delete [] code_lengths;return i;}
 for(i=2,len=11,code=0; code<NLLCODES-268; i<<=1)
   for(j=code+4; code<j; len+=i)len_base[code++]=(unsigned char)len;
 for(i=1,code=0; code<NLLCODES-268; i++)
   for(j=code+4; code<j; code++)len_extra[code]=i;
 for(code=0,len=1; code<NLLCODES-268; len=(len<<1)+1)
   for(j=code+4; code<j; code++)len_mask[code]=(unsigned char)len;
 for(hcode=2,dist=5,code=0; code<NDCODES-6; hcode<<=1)
  {
   dist_base[code]=dist; dist+=hcode;
   dist_base[code+1]=dist; dist+=hcode;
   code+=2;
  }
 for(i=1,code=0; code<NDCODES-6; i++,code+=2)
   dist_extra[code]=dist_extra[code+1]=i;
 for(code=0,dist=1; code<NDCODES-6; dist=(dist<<1)+1,code+=2)
   dist_mask[code]=dist_mask[code+1]=dist;
 codelen_src=code_lengths-numcodes;
 last_dist=0;last_dist2=0;
 code=256;
 numtrees+=!numtrees;
 while(dest<output_end)
  {
   if(code==256)
    {
     if(!numtrees)break;
     numtrees--;
     codelen_src+=numcodes;
     make_codes(huffcodes,codelen_src,NLLCODES);
     make_decode_tables(llcode_table,llcode_chain,huffcodes,codelen_src,LLTTBITS,NLLCODES);
     codelen_src+=NLLCODES;
     for(i=0;i<num_dist_trees;i++)
      {
       make_codes(huffcodes,codelen_src,g_ncodes[i]);
       make_decode_tables(distcode_table[i],distcode_chain[i],huffcodes,codelen_src,DTTBITS,g_ncodes[i]);
       codelen_src+=g_ncodes[i];
      }
     codelen_src-=numcodes;
     code=0;
    }
   code=llcode_table[getbits(LLTTBITS)&(LLTTSIZE-1)];
   if(code<0)
    {
     if(code==-MAX_NCODES)break;
     hcode=getbits(MAXCODELEN)>>LLTTBITS;
     code=-code;
     do
      {
       code=llcode_chain[code][hcode&1];
       hcode>>=1;
      }
     while(code>0);
     if(code==-MAX_NCODES)break;
     code=-code;
    }
   USEDBITS(codelen_src[code]);
   if(code<256)*dest++=code;
   else if(code>256)
    {
     if(code<266)len=code-255;
     else if(code<LONGMATCHCODE)
      {
       len=getbits(5);
       USEDBITS(len_extra[code-266]);
       len=(len&len_mask[code-266])+len_base[code-266];
      }
     else if(code==LONGMATCHCODE)
      {
       len=(getbits(LONGMATCHBITS)&LONGMATCHMASK)+259;
       USEDBITS(LONGMATCHBITS);
      }
     else
      {
       len=getbits(3)&7;
       USEDBITS(3);
       g_mmlist[g_mmptr++]=(dest-output)|(len<<24);
       continue;
      }
     treenum=(len==2)+((dist_split&(len==3))<<1);
     code=distcode_table[treenum][getbits(DTTBITS)&(DTTSIZE-1)];
     if(code<0)
      {
       if(code==-MAX_NCODES)break;
       hcode=getbits(MAXCODELEN)>>DTTBITS;
       code=-code;
       do
        {
         code=distcode_chain[treenum][code][hcode&1];
         hcode>>=1;
        }
       while(code>0);
       if(code==-MAX_NCODES)break;
       code=-code;
      }
     USEDBITS(codelen_src[code+g_ncoffset[treenum]]);
     if(!code)dist=last_dist;
     else if(code==1)
      {
       dist=last_dist2;
       last_dist2=last_dist;
       last_dist=dist;
      }
     else
      {
       if(code<6)dist=code-1;
       else
        {
         dist=getbits(18);
         USEDBITS(dist_extra[code-6]);
         dist=(dist&dist_mask[code-6])+dist_base[code-6];
         last_dist2=last_dist;
         last_dist=dist;
        }
      }
     if(dist<=(unsigned long)(dest-output) && dest<output_end)
      {
       unsigned long avail=(unsigned long)(output_end-dest);
       if(len>avail)len=avail;
       if(len)
        {
         unsigned char *dst=dest;
         const unsigned char *src=dest-(signed)dist;
         if(dist==0)
          {
           dest=dst+len;
          }
         else if(dist==1)
          {
           memset(dst,src[0],(size_t)len);
           dest=dst+len;
          }
         else if(dist>=len)
          {
           memcpy(dst,src,(size_t)len);
           dest=dst+len;
          }
         else
          {
           unsigned long done=dist;
           memcpy(dst,src,(size_t)dist);
           while(done<len)
            {
             unsigned long chunk=len-done;
             if(chunk>done)chunk=done;
             memcpy(dst+done,dst,(size_t)chunk);
             done+=chunk;
            }
           dest=dst+len;
          }
        }
      }
    }
  }
 delete [] code_lengths;
 if(mm)reverse_mm(output,start+exsize);
 return dest-output-start;
}

int CImpTool::load_hcodes(unsigned char *hclengths, int ncodes, int ntrees, int exsize)
{
 int i,j,dzrpt,zrpt,len,hcode,code;
 unsigned char hlclens[NLENCODES];
 unsigned char *hcldest,*hclend,*hclrpt;
 unsigned long huffcodes[NLENCODES];
 int ttable[HCTTSIZE];
 int hdchain[NLENCODES][2];

 if(!ntrees){load_fixed_codes(hclengths,exsize);return 0;}
 memset(hlclens,0,NLENCODES);
 for(i=0,j=1;i<NLENCODES;)
  {
   code=getbits(5)&31;
   USEDBITS(5);
   if(code<2)
    {i+=j<<code;
     j<<=1;}
   else
    {if(code>MAXCODELEN+1)return -3;
     hlclens[i++]=code-1;
     j=1;}
  }
 make_codes(huffcodes,hlclens,NLENCODES);
 make_decode_tables(ttable,hdchain,huffcodes,hlclens,HCTTBITS,NLENCODES);
 hcldest=hclengths;
 hclend=hclengths+ncodes*ntrees;
 hclrpt=hclengths+ncodes;
 len=0;dzrpt=1;zrpt=1;
 while(hcldest<hclend)
  {
   code=ttable[getbits(HCTTBITS)&(HCTTSIZE-1)];
   if(code<0)
    {
     if(code==-MAX_NCODES)return -3;
     hcode=getbits(MAXCODELEN)>>HCTTBITS;
     code=-code;
     do
      {
       code=hdchain[code][hcode&1];
       hcode>>=1;
      }
     while(code>0);
     if(code==-MAX_NCODES)return -3;
     code=-code;
    }
   USEDBITS(hlclens[code]);
   if(code>=DZRUN)
    {
     code=dzrpt<<(code-DZRUN);
     while(code-- && hcldest<hclend)
      {
       if(hcldest>=hclrpt && hcldest[-ncodes])len=hcldest[-ncodes];
       *hcldest++=len;
      }
     dzrpt<<=1;
     zrpt=1;
    }
   else if(code>=ZRUN)
    {
     code=zrpt<<(code-ZRUN);
     while(code-- && hcldest<hclend)*hcldest++=0;
     zrpt<<=1;
     dzrpt=1;
    }
   else
    {
     if(hcldest>=hclrpt && hcldest[-ncodes])len=code+hcldest[-ncodes];
     else len+=code;
     if(len>MAXCODELEN)len-=MAXCODELEN+1;
     *hcldest++=len;
     dzrpt=1;zrpt=1;
    }
  }
 for(hcldest=hclengths;hcldest<hclend;hcldest++)if(*hcldest>MAXCODELEN)return -3;
 return 0;
}

void CImpTool::reverse_mm(unsigned char *block,int bsize)
{
 int m,d;
 unsigned char *src,*end;
 
 for(m=0;m<g_mmptr;m++)
  {
   d=-(signed)(g_mmlist[m]>>24);
   if(!d)continue;
   src=block+(g_mmlist[m]&0xFFFFFF);
   end=block+bsize;
   if(m<g_mmptr-1)end=block+(g_mmlist[m+1]&0xFFFFFF);
   while(src<end)*src+=src[d],src++;
  }
}

void CImpTool::redo_mm(unsigned long overlap)
{
 int mmptr,d;
 unsigned char *start,*src,*end;
 
 start=g_blockbuffer+g_blockstart-overlap;
 if(start<g_blockbuffer)start=g_blockbuffer;
 for(mmptr=g_mmptr-1;mmptr>=0;mmptr--)
  {
   d=-(signed)(g_mmlist[mmptr]>>24);
   if(!d)continue;
   end=g_blockbuffer+(g_mmlist[mmptr]&0xFFFFFF);
   if(end<start)end=start;
   src=g_blockbuffer+g_blockstart;
   if(mmptr<g_mmptr-1)src=g_blockbuffer+(g_mmlist[mmptr+1]&0xFFFFFF);
   for(src--;src>=end;src--)*src-=src[d];
   if(end<=start)break;
  }
}


void CImpTool::make_codes(unsigned long *huffcodes,unsigned char *hclengths,int ncodes)
{
 unsigned long i,j,k,l,count[MAXCODELEN+1],nextcode[MAXCODELEN+1];

 memset(count,0,sizeof(count));
 for(i=0;i<(unsigned)ncodes;i++)count[hclengths[i]]++;
 count[0]=0;
 for(i=1,k=0;i<=MAXCODELEN;i++)
  {
   k=(k+count[i-1])<<1;
   nextcode[i]=k;
  }
 for(i=0;i<(unsigned)ncodes;i++)
  {
   j=hclengths[i];
   if(j)
    {
     l=0;
     k=nextcode[j]++;
     for(;j>0;j--)
      {
       l<<=1;
       l+=k&1;
       k>>=1;
      }
     huffcodes[i]=l;
    }
  }
}

int CImpTool::make_decode_tables(int *ttable, int hdchain[][2], unsigned long *huffcodes,unsigned char *hclengths, int ttbits, int ncodes)
{
 int hdnode,hdndest,i,ttsize;
 unsigned long base,n,hcode;

 ttsize=1<<ttbits;
 if(hdchain)for(i=0;i<ncodes;i++)hdchain[i][0]=hdchain[i][1]=-MAX_NCODES;
 for(i=0;i<ttsize;i++)ttable[i]=-MAX_NCODES;
 hdndest=1;
 for(i=0;i<ncodes;i++)if(hclengths[i])
  {
   base=1<<hclengths[i];
   n=huffcodes[i];
   if(base<=(unsigned)ttsize)
    {
     while(n<(unsigned)ttsize) /*n should be less than ttsize but it might be invalid*/
      {
       ttable[n]=i;
       n+=base;
      }
    }
   else if(hdchain)
    {
     base=hclengths[i]-ttbits-1;
     n&=ttsize-1;
     hcode=huffcodes[i]>>ttbits;
     if(ttable[n]==-MAX_NCODES)
      {
       ttable[n]=-hdndest;
       hdnode=hdndest++;
      }
     else
      {
       hdnode=-ttable[n];
       while(hdchain[hdnode][hcode&1]>=0)
        {
         hdnode=hdchain[hdnode][hcode&1];
         hcode>>=1;
         base--;
        }
      }
     while(base--)
      {
       if(hdndest==ncodes)return -3;
       hdchain[hdnode][hcode&1]=hdndest;
       hdnode=hdndest++;
       hcode>>=1;
      }
     hdchain[hdnode][hcode&1]=-i;
    }
  }
 return 0;
}

void CImpTool::load_fixed_codes(unsigned char *hclens,int exsize)
{
 memset(hclens,8,244);
 memset(hclens+244,9,17);
 hclens[256]=0;
 memset(hclens+261,10,5);
 memset(hclens+266,11,NLLCODES-266);
 if(exsize<=8192)
  {memset(hclens+NLLCODES,4,4);
   memset(hclens+NLLCODES+4,5,24);
   memset(hclens+NLLCODES+28,0,NDCODES-28);}
 else
  {memset(hclens+NLLCODES,5,22);
   memset(hclens+NLLCODES+22,6,NDCODES-22);}
 memset(hclens+NLLCODES+NDCODES,4,ND2CODES);
 hclens[NLLCODES+NDCODES]=3;
 hclens[NLLCODES+NDCODES+1]=3;
}



int CImpTool::e8ut_crc_write(FILE *outfile,unsigned char *block,int size,unsigned long e8offset,unsigned long srcsize,int last)
{
 int i,w;
 unsigned char *src,*src2,*end;

 if(g_e8extra)
  {
   i=sizeof(g_e8buf)-g_e8extra;
   memcpy(g_e8buf+g_e8extra,block,i>size ? size : i);
   if(i>size)block=g_e8buf,size+=g_e8extra,e8offset-=g_e8extra;
   else
    {
     if(g_e8t==2)i=e8ut_crc_wr16(outfile,g_e8buf,g_e8extra,e8offset-g_e8extra);
     else i=e8ut_crc_wr32(outfile,g_e8buf,g_e8extra,e8offset-g_e8extra,srcsize);
     if(i<0)return i;
     block+=i;
     e8offset+=i;
     size-=i;
    }
  }
 if(g_e8t==2)i=e8ut_crc_wr16(outfile,block,size-g_e8t,e8offset);
 else i=e8ut_crc_wr32(outfile,block,size-g_e8t,e8offset,srcsize);
 if(i<0)return i;
 end=block+size;
 src=end-g_e8t+i;
 src2=src;
 if(last)
  src2=end;
 else
  {
   unsigned char *p=(unsigned char*)memchr(src,0xE8,(size_t)(end-src));
   src2=p?p:end;
  }
 if(src2>src)
  {
   g_crc=calc_crc(src,(unsigned long)(src2-src),g_crc);
   w=fwrite(src,1,src2-src,outfile);
   if(w<src2-src)return -3;
  }
 g_e8extra=end-src2;
 if(g_e8extra)memmove(g_e8buf,src2,g_e8extra);
 return 0;
}

int CImpTool::e8ut_crc_wr16(FILE *outfile,unsigned char *block,int size,unsigned long e8offset)
{
 unsigned char buffer[16384];
 int w;
 unsigned int u;
 unsigned char *src,*end,*dest;

 src=block;
 end=block+size;
 dest=buffer;
 while(src<end)
  {
   unsigned char *p;
   if(end-src>sizeof(buffer)-3)end=src+sizeof(buffer)-3;
   while(src<end)
    {
     p=(unsigned char*)memchr(src,0xE8,(size_t)(end-src));
     if(!p)p=end;
     if(p>src)
      {
       unsigned long run=(unsigned long)(p-src);
       memcpy(dest,src,(size_t)run);
       g_crc=calc_crc(dest,run,g_crc);
       dest+=run; src=p;
      }
     if(src>=end)break;
     {
      unsigned char *op=dest;
      *op++=0xE8; src++;
      u=(src[0]+(src[1]<<8))-(unsigned short)(e8offset+(src-block));
      op[0]=(unsigned char)u;
      op[1]=(unsigned char)(u>>8);
      src+=2;
      g_crc=calc_crc(dest,(unsigned long)((op+2)-dest),g_crc);
      dest=op+2;
     }
    }
   w=fwrite(buffer,1,dest-buffer,outfile);
   dest=buffer;
   end=block+size;
  }
 return src-end;
}

int CImpTool::e8ut_crc_wr32(FILE *outfile,unsigned char *block,int size,unsigned long e8offset,unsigned long srcsize)
{
 unsigned char buffer[16384];
 int i,j,w;
 unsigned char *src,*end,*end2,*dest;

 src=block;
 end=block+size;
 dest=buffer;
 if(end-src>sizeof(buffer)-5)end=src+sizeof(buffer)-5;
 while(src<end)
  {
   unsigned char *p;
   if(end-src>sizeof(buffer)-5)end=src+sizeof(buffer)-5;
   while(src<end)
    {
     p=(unsigned char*)memchr(src,0xE8,(size_t)(end-src));
     if(!p)p=end;
     if(p>src)
      {
       unsigned long run=(unsigned long)(p-src);
       memcpy(dest,src,(size_t)run);
       g_crc=calc_crc(dest,run,g_crc);
       dest+=run; src=p;
      }
     if(src>=end)break;
     {
      unsigned char *op=dest;
      *op++=0xE8; src++;
      i=src[0]+(src[1]<<8)+(src[2]<<16)+(src[3]<<24);
      j=e8offset+(src-block);
      if(i<0 && i>=-j)i=srcsize-i-j-1;
      else if((unsigned int)i<(unsigned int)srcsize)i-=j;
      src+=4;
      for(end2=op+4;op<end2;op++,i>>=8)
       *op=(unsigned char)i;
      g_crc=calc_crc(dest,(unsigned long)((op)-dest),g_crc);
      dest=op;
     }
    }
   w=fwrite(buffer,1,dest-buffer,outfile);
   dest=buffer;
   end=block+size;
  }
 return src-end;
}
