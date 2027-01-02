
#include "stdafx.h"
#include "ArjTool.h"
#include "LzhDecoder2.h"

bool CArjTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
//--------------------------------------------------------------------//

	return (-1!=FindHeader( hdr,siz ));
}

bool CArjTool::Extract( const char* fname,const char* ddir )
{
	m_atEnd = false;
	m_badHeader = false;
	// 書庫オープン
	if( !(arj = fopen( fname,"rb" )) )
		return false;
	// ヘッダ探し
	unsigned long siz = fread( CTool::common_buf, 1, 50000, arj );
	int skps = FindHeader( CTool::common_buf, siz );
	if( -1==skps )
	{
		fclose( arj );
		return false;
	}
	fseek( arj,skps,SEEK_SET );
	if( !ReadHeader() ) // 一個読み捨て
	{
		fclose( arj );
		return false;
	}

	// 各格納ファイルを処理
	while( ReadHeader() )
	{
		char* name;
		CLzhDecoder2 lzh;

		// 正常なヘッダかどうか検証 & 出力先ファイル作成
		if( !IsValidFlags()	)
		{
			if( !SkipCompressed() ) { fclose( arj ); return false; }
			continue;
		}
		
		if (m_Endflg) return true;//追加 By Bonty
		if (!CheckStr(h_Filename))//追加 By Bonty
		{
			if( !SkipCompressed() ) { fclose( arj ); return false; }
			continue;
		}

		if( h_FileType==3 )
		{
			char* dname = kiutil::pathMake( h_Filename );
			if( !kiutil::m_nodir && dname && *dname )
				CreateDirectory( dname,NULL );
			if( !SkipCompressed() ) { fclose( arj ); return false; }
			continue;
		}

		long dataPos = ftell( arj );
		if( dataPos<0 ) { fclose( arj ); return false; }
		out = fopen( name=kiutil::pathMake(h_Filename),
								(h_FileType&1)?"w":"wb" );
		if( !out )
		{
			if( !SkipCompressed() ) { fclose( arj ); return false; }
			continue;
		}

		// 展開
		crc = 0xffffffff;
		outCount = 0;
		writeError = false;
		bool decOk = true;
		switch( h_Method )
		{
		case 0:
			lzh.Decode( LH0,arj,h_Compsize,NULL,h_Origsize,WriteProc,this,true );
			break;
		case 1:
		case 2:
		case 3:
			lzh.Decode( ARJ,arj,h_Compsize,NULL,h_Origsize,WriteProc,this,true );
			break;
		case 4:
			if( h_ArjVer==1 )
				decOk = Decode_old4();
			else
				decOk = Decode_f();
			break;
		case 7:
			lzh.Decode( ARJ7,arj,h_Compsize,NULL,h_Origsize,WriteProc,this,true );
			break;
		default:
			decOk = false;
			break;
		}
		if( writeError ) decOk = false;
		if( outCount!=h_Origsize || (crc^0xffffffff)!=h_FileCRC ) decOk = false;
		

		// 後処理
		fclose( out );
		out = NULL;

		if( !decOk )
		{
			DeleteFile( name );
			fclose( arj );
			return false;
		}
		if( !SeekAfterData( dataPos ) )
		{
			fclose( arj );
			return false;
		}
		kiutil::timeSet(name,(WORD)(h_TimeStamp>>16),(WORD)h_TimeStamp);
		SetFileAttributes( name,h_Attrib & (FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM|FILE_ATTRIBUTE_ARCHIVE) );
	}

	if( m_badHeader )
	{
		fclose( arj );
		return false;
	}
    fclose( arj );
	return true;
}

/**********************************************************/

static BYTE fget_byte(FILE* f)
{
	return getc(f);//    error(M_CANTREAD, "");
}
static WORD fget_word(FILE* f)
{
	WORD b0=fget_byte(f);
	WORD b1=fget_byte(f);
	return (b1<<8)+b0;
}
#define fget_crc fget_longword
static DWORD fget_longword(FILE* f)
{
	DWORD b0=fget_byte(f);
	DWORD b1=fget_byte(f);
	DWORD b2=fget_byte(f);
	DWORD b3=fget_byte(f);
	return (b3<<24)+(b2<<16)+(b1<<8)+b0;
}

/**************************************************************/

////////////////////
#define ARJ_X_VERSION     3

#define BINARY_TYPE       0
#define TEXT_TYPE         1
#define DIR_TYPE          3

#define COMMENT_MAX    2048
#define FIRST_HDR_SIZE   30
#define HEADERSIZE_MAX (FIRST_HDR_SIZE + 10 + ARJ_FNAME_MAX + COMMENT_MAX)

#define CRC_MASK 0xffffffff

#define HEADER_ID     0xEA60
#define HEADER_ID_HI    0xEA
#define HEADER_ID_LO    0x60
/////////////////////

size_t CArjTool::fread_crc(void* p,size_t n,FILE* f)
{
	n = fread(p,1,n,f);
	UpdateCRC( (BYTE*)p,n );
	return n;
}

void CArjTool::fwrite_crc(BYTE* p,int n)
{
	if( n<=0 ) return;
	UpdateCRC(p,n);
	outCount += (DWORD)n;
	if( out && ::fwrite(p,1,(size_t)n,out)!=(size_t)n )
		writeError = true;
}

void CArjTool::WriteProc( const unsigned char* p, unsigned int n, void* ctx )
{
	CArjTool* t = (CArjTool*)ctx;
	if( !t || !t->out || n==0 ) return;
	t->UpdateCRC( p, (int)n );
	t->outCount += (DWORD)n;
	if( ::fwrite( p,1,(size_t)n,t->out )!=(size_t)n )
		t->writeError = true;
}

bool CArjTool::SkipCompressed()
{
	if( h_Compsize>0x7FFFFFFFUL )
		return false;
	return fseek( arj,(long)h_Compsize,SEEK_CUR )==0;
}

bool CArjTool::SeekAfterData( long start )
{
	if( start<0 || h_Compsize>0x7FFFFFFFUL )
		return false;
	if( (unsigned long)start > 0x7FFFFFFFUL-h_Compsize )
		return false;
	return fseek( arj, start+(long)h_Compsize, SEEK_SET )==0;
}

int CArjTool::FindHeader( const unsigned char* hdr, unsigned long siz )
{
	if( siz<6 ) return -1;
	unsigned long last = siz-4;
	if( last>50000 ) last = 50000;
	for( unsigned long i=0; i<last; i++ )
	{
		// Flag
		if( hdr[i] != HEADER_ID_LO )
			continue;
		if( hdr[i+1] != HEADER_ID_HI )
			continue;
		// Header_size
		unsigned long hsiz = (unsigned long)hdr[i+2] + ((unsigned long)hdr[i+3]<<8);
		if( hsiz < FIRST_HDR_SIZE || hsiz > HEADERSIZE_MAX )
			continue;
		if( i+4+hsiz+4 > siz )
			continue;
		// Crc
		crc = CRC_MASK;
		UpdateCRC( hdr+(i+4),(int)hsiz );
		DWORD hcrc = (hdr[i+4+hsiz+0]
				   + (hdr[i+4+hsiz+1]<<8)
				   + (hdr[i+4+hsiz+2]<<16)
				   + (hdr[i+4+hsiz+3]<<24));
		if( (crc^CRC_MASK) == hcrc )
			return (int)i;
	}
	return -1;
}

bool CArjTool::ReadHeader()
{
	m_atEnd = false;
	m_badHeader = false;
	WORD header_id = fget_word(arj);
	if( header_id!=HEADER_ID )
	{
		m_badHeader = true;
		return false;
	}

	h_Size = fget_word(arj);
	if( h_Size==0 )
	{
		m_atEnd = true;
		return false;
	}
	if( h_Size<FIRST_HDR_SIZE || h_Size>HEADERSIZE_MAX )
	{
		m_badHeader = true;
		return false;
	}

	BYTE header[HEADERSIZE_MAX],*ph=header;
	crc = CRC_MASK;
	if( fread_crc( header,h_Size,arj )!=h_Size )
	{
		m_badHeader = true;
		return false;
	}
	h_CRC = fget_crc(arj);
	if( (crc^CRC_MASK)!=h_CRC )
	{
		m_badHeader = true;
		return false;
	}

	h_1stSize = *(ph++);
	h_ArjVer = *(ph++);
	h_ArjXVer = *(ph++);
	h_OS = *(ph++);
	h_Flags = *(ph++);
	h_Method = *(ph++);
	h_FileType = *(ph++);
	(ph++);
	h_TimeStamp = (ph[3]<<24)+(ph[2]<<16)+(ph[1]<<8)+ph[0];	ph+=4;
	h_Compsize = (ph[3]<<24)+(ph[2]<<16)+(ph[1]<<8)+ph[0];	ph+=4;
	h_Origsize = (ph[3]<<24)+(ph[2]<<16)+(ph[1]<<8)+ph[0];	ph+=4;
	h_FileCRC = (ph[3]<<24)+(ph[2]<<16)+(ph[1]<<8)+ph[0];	ph+=4;
	h_EntryPos = (ph[1]<<8)+ph[0];	ph+=2;
	h_Attrib = (ph[1]<<8)+ph[0];	ph+=2;;
	h_HostData = (ph[1]<<8)+ph[0];	ph+=2;;
	if( h_1stSize<FIRST_HDR_SIZE || h_1stSize>=h_Size )
	{
		m_badHeader = true;
		return false;
	}
	const BYTE* fn = header+h_1stSize;
	DWORD avail = h_Size-h_1stSize;
	const BYTE* nul = (const BYTE*)memchr( fn,0,(size_t)avail );
	if( !nul )
	{
		m_badHeader = true;
		return false;
	}
	unsigned long flen = (unsigned long)(nul-fn);
	if( flen>=ARJ_FNAME_MAX ) flen = ARJ_FNAME_MAX-1;
	memcpy( h_Filename,fn,flen );
	h_Filename[flen] = 0;
	if( h_OS != 0 && h_OS < 10 )//MSDOS/WIN95じゃなければASCII以外通さない。
	{
		char* pp=h_Filename;
		while(*pp)
			*(pp++)&=0x7f;
	}

	// 拡張ヘッダ読み捨て
	WORD extheadersize;
	int extguard = 0;
	while( (extheadersize=fget_word(arj))!=0 )
	{
		if( extheadersize==0xFFFF || extheadersize>HEADERSIZE_MAX ||
		    ++extguard>1024 )
		{
			m_badHeader = true;
			return false;
		}
		if( fseek( arj,(long)extheadersize+4,SEEK_CUR )!=0 )
		{
			m_badHeader = true;
			return false;
		}
	}

	return true;
}

bool CArjTool::IsValidFlags()
{
	if( h_ArjXVer>ARJ_X_VERSION )
		return false;
	if( (h_Flags&0x01)!=0 )
		return false;
	if( h_Method>4 && h_Method!=7 )
		return false;
	if( h_FileType!=BINARY_TYPE && h_FileType!=TEXT_TYPE &&
	    h_FileType!=DIR_TYPE )
		return false;
	return true;
}

/************************************************************************/

void CArjTool::init_getbits()
{
	bitbuf = 0;
	subbitbuf = 0;
	bitcount = 0;
	fillbuf(16);
}

void CArjTool::fillbuf(int n)
{
	bitbuf = (bitbuf<<n)&0xFFFF;
	while( n>bitcount )
	{
		bitbuf |= subbitbuf << (n -= bitcount);
		if( m_compLeft!=0 )
		{
			m_compLeft--;
			int ch = getc(arj);
			if( ch==EOF )
			{
				subbitbuf = 0;
				if( ++zeroPad>64 ) inputOverrun = true;
			}
			else
				subbitbuf = (BYTE)ch;
		}
		else
		{
			subbitbuf = 0;
			if( ++zeroPad>64 ) inputOverrun = true;
		}
		bitcount = 8;
	}
	bitbuf |= subbitbuf >> (bitcount -= n);
}

#define CODE_BIT 16
#define ARJ_DICSIZE 26624
#define THRESHOLD    3
#define STRTP          9
#define STOPP         13
#define STRTL          0
#define STOPL          7

#define BFIL {getbuf|=bitbuf>>getlen;fillbuf(CODE_BIT-getlen);getlen=CODE_BIT;}
#define GETBIT(c) {if(getlen<=0)BFIL c=(getbuf&0x8000)!=0;getbuf<<=1;getlen--;}
#define BPUL(l) {getbuf<<=l;getlen-=l;}
#define GETBITS(c,l) {if(getlen<l)BFIL c=(WORD)getbuf>>(CODE_BIT-l);BPUL(l)}

short CArjTool::decode_ptr()
{
	short c,width,plus,pwr;

	plus = 0;
	pwr = 1 << (STRTP);
	for( width=(STRTP); width<(STOPP); width++ )
	{
		GETBIT(c);
		if( c==0 )
			break;
		plus += pwr;
		pwr <<= 1;
	}
	if( width!=0 )
		GETBITS(c, width);
	c += plus;
	return c;
}

short CArjTool::decode_len()
{
	short c,width,plus,pwr;

	plus = 0;
	pwr = 1 << (STRTL);
	for( width=(STRTL); width<(STOPL); width++ )
	{
		GETBIT(c);
		if( c==0 )
			break;
		plus += pwr;
		pwr <<= 1;
	}
	if( width!=0 )
		GETBITS(c, width);
	c += plus;
	return c;
}

bool CArjTool::Decode_f()
{
	BYTE* text = new BYTE[ARJ_DICSIZE];
	if( !text ) return false;
	memset( text,' ',ARJ_DICSIZE );
	m_compLeft = h_Compsize;
	inputOverrun = false;
	zeroPad = 0;

	init_getbits();
	getlen = getbuf = 0;

	short pos,i,j,c,r=0;
	DWORD count=0;
	bool ok = true;
	while( count<h_Origsize && !inputOverrun && !writeError )
	{
		c = decode_len();
		if( inputOverrun ) break;
		if( c==0 )
		{
			GETBITS(c, 8);
			if( inputOverrun ) break;
			text[r] = (BYTE)c;
			count++;
			if( ++r>=ARJ_DICSIZE )
			{
				r=0;
				fwrite_crc(text,ARJ_DICSIZE);
			}
		}
		else
		{
			j = c - 1 + THRESHOLD;
			if( (DWORD)j > h_Origsize-count )
			{
				ok = false;
				break;
			}
			count += j;
			pos = decode_ptr();
			if( inputOverrun ) break;
			if( (i=r-pos-1)<0 )
				i += ARJ_DICSIZE;
			while( j-->0 )
			{
				text[r] = text[i];
				if( ++r>=ARJ_DICSIZE )
				{
					r = 0;
					fwrite_crc(text,ARJ_DICSIZE);
				}
				if( ++i>=ARJ_DICSIZE )
					i = 0;
			}
		}
	}
	if( r!=0 && ok && !writeError )
		fwrite_crc(text,r);
	if( count!=h_Origsize || writeError ) ok = false;

	delete [] text;
	return ok;
}
// ARJ 0.13a/0.14a method 4 (pre-0.15): LZSS with an 8K ring and
// Elias-gamma-style length/pointer codes (see ARJ013a.lst sub_15CB3).
struct ArjOld4Reader
{
	FILE* f;
	DWORD left;
	BYTE buf[4096];
	int pos;
	int len;
	int cur;
	int bitpos;
	bool overrun;
};

static int ArjOld4GetByte( ArjOld4Reader* r )
{
	if( r->pos>=r->len )
	{
		if( r->left==0 )
		{
			r->overrun = true;
			return -1;
		}
		DWORD want = r->left < (DWORD)sizeof(r->buf) ? r->left : (DWORD)sizeof(r->buf);
		size_t got = fread( r->buf,1,(size_t)want,r->f );
		if( got==0 )
		{
			r->overrun = true;
			return -1;
		}
		r->left -= (DWORD)got;
		r->pos = 0;
		r->len = (int)got;
	}
	return r->buf[r->pos++];
}

static int ArjOld4GetBit( ArjOld4Reader* r )
{
	if( r->bitpos==0 )
	{
		int c = ArjOld4GetByte( r );
		if( c<0 ) return 0;
		r->cur = c;
		r->bitpos = 8;
	}
	r->bitpos--;
	return (r->cur >> r->bitpos) & 1;
}

static bool ArjOld4GetBits( ArjOld4Reader* r, int n, unsigned long* out )
{
	unsigned long v = 0;
	while( n-- > 0 )
	{
		v = (v<<1) | (unsigned long)ArjOld4GetBit( r );
		if( r->overrun ) return false;
	}
	*out = v;
	return true;
}

bool CArjTool::Decode_old4()
{
	BYTE* ring = new BYTE[8192];
	if( !ring ) return false;
	memset( ring,' ',8192 );

	ArjOld4Reader rd;
	rd.f = arj;
	rd.left = h_Compsize;
	rd.pos = rd.len = 0;
	rd.cur = 0;
	rd.bitpos = 0;
	rd.overrun = false;

	DWORD produced = 0;
	int pos = 0;
	bool ok = true;
	while( produced<h_Origsize && ok )
	{
		int k = 0;
		while( ArjOld4GetBit( &rd )==1 )
		{
			if( ++k>16 ) { ok = false; break; }
		}
		if( rd.overrun ) { ok = false; break; }
		if( !ok ) break;

		unsigned long val = 0;
		if( k!=0 )
		{
			unsigned long low = 0;
			if( !ArjOld4GetBits( &rd,k,&low ) ) { ok = false; break; }
			val = ((1UL<<k)-1) + low;
		}
		if( val==0 )
		{
			unsigned long c = 0;
			if( !ArjOld4GetBits( &rd,8,&c ) ) { ok = false; break; }
			ring[pos] = (BYTE)c;
			pos = (pos+1)&8191;
			produced++;
			if( pos==0 )
			{
				WriteProc( ring,8192,this );
				if( writeError ) { ok = false; break; }
			}
		}
		else
		{
			unsigned long length = val + 2;
			if( length > (unsigned long)(h_Origsize-produced) ) { ok = false; break; }
			int pbits = 0;
			while( ArjOld4GetBit( &rd )==1 )
			{
				if( ++pbits>16 ) { ok = false; break; }
			}
			if( !ok || rd.overrun ) { ok = false; break; }
			unsigned long low = 0;
			if( !ArjOld4GetBits( &rd,9+pbits,&low ) ) { ok = false; break; }
			unsigned long ptr = 512UL*((1UL<<pbits)-1UL) + low;
			int src = (int)(((unsigned long)pos - ptr - 1UL) & 0x1FFFU);
			for( unsigned long j=0; j<length; j++ )
			{
				BYTE ch = ring[src];
				src = (src+1)&8191;
				ring[pos] = ch;
				pos = (pos+1)&8191;
				produced++;
				if( pos==0 )
				{
					WriteProc( ring,8192,this );
					if( writeError ) { ok = false; break; }
				}
			}
		}
	}
	if( ok && pos!=0 && !writeError )
		WriteProc( ring,pos,this );
	if( produced!=h_Origsize || writeError )
		ok = false;
	delete [] ring;
	return ok;
}

