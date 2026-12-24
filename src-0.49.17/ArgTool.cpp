
#include "stdafx.h"
#include "ArgTool.h"

bool CArgTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
//--------------------------------------------------------------------//

	if( siz<26 )
		return false;

	// "最初のエントリのサイズ＜arg書庫全体のサイズ" なはず
	unsigned long entsiz=
		(hdr[22])+(hdr[23]<<8)+(hdr[24]<<16)+(hdr[25]<<24);
	if( hdr[0]!=0 || fsize<entsiz+26 )
		return false;
	if(hdr[1]==0)
		return false;
	// entry name must contain a real character (CP/M LBR has blank names)
	{ int i; for(i=1;i<=12;i++) if(hdr[i]!=0 && hdr[i]!=0x20) break;
	  if(i>12) return false; }

	// 次のエントリのスタートは 0 (ARG_START) か
	// 1 (ARG_END) なはず。
	int c=2;
	if( entsiz+26 < siz )
		c = hdr[entsiz+26];
	else
	{
		FILE* fp = fopen( fname,"rb" );
		fseek( fp, entsiz+26, SEEK_SET );
		c = fgetc( fp );
		fclose( fp );
	}

	return (c==(c&1));
}

// 展開用構造体
struct TREE_ELEM
{
	bool bStop;
	unsigned char data;
	struct TREE_ELEM *pChild[2];
};
struct FLOOR_ELEM
{
	BYTE byChar;
	int	 iFloor;
};
// ツリー構成
static void NextFloor( int floor,TREE_ELEM *p,const FLOOR_ELEM*& ptrFl )
{
	if( ptrFl->iFloor!=floor )
	{
		p->bStop=false; // 下へ参りま～す(爆)
		floor++;
		NextFloor( floor,p->pChild[0]=new TREE_ELEM,ptrFl );
		NextFloor( floor,p->pChild[1]=new TREE_ELEM,ptrFl );
	}
	else
	{
		p->bStop=true; // 終点～
		p->data =(ptrFl++)->byChar;
	}
}
// ソート用
static int CompFloorElem(const void* f1,const void* f2)
{
	if(((const FLOOR_ELEM*)f1)->iFloor<((const FLOOR_ELEM*)f2)->iFloor)
		return -1;
	if(((const FLOOR_ELEM*)f1)->iFloor>((const FLOOR_ELEM*)f2)->iFloor)
		return  1;
	if(((const FLOOR_ELEM*)f1)->byChar<((const FLOOR_ELEM*)f2)->byChar)
		return -1;
	return (((FLOOR_ELEM*)f1)->byChar>((FLOOR_ELEM*)f2)->byChar);
}
// 再帰でツリーを解放
static void DeleteTree( TREE_ELEM *p )
{
	if( !p->bStop )
		DeleteTree( p->pChild[0] ),DeleteTree( p->pChild[1] );
	delete p;
}

#define ARG_BUF_SIZE 16384
#define ARG_DECODE_BITS 12
#define ARG_DECODE_TABLE_SIZE (1 << ARG_DECODE_BITS)
#define ARG_DECODE_MASK (ARG_DECODE_TABLE_SIZE - 1)
#define ARG_STF_NULL_BITS 0
#define ARG_STF_EMPTY 100
#define ARG_STF_LESS -2

struct ARGSTREAM
{
	FILE* fp;
	unsigned char* buf;
	int pos;
	int len;
	unsigned long bitbuf;
	int bitcount;
};

static void ArgRefill( ARGSTREAM* s )
{
	s->len = (int)fread( s->buf,1,ARG_BUF_SIZE,s->fp );
	s->pos = 0;
}

static int ArgGetBit( ARGSTREAM* s )
{
	int bit;
	if( s->bitcount==0 )
	{
		if( s->pos>=s->len )
		{
			ArgRefill( s );
			if( s->len<=0 )
				return 0;
		}
		s->bitbuf = (unsigned long)(unsigned char)s->buf[s->pos++];
		s->bitcount = 8;
	}
	bit = (int)(s->bitbuf & 1u);
	s->bitbuf >>= 1;
	s->bitcount--;
	return bit;
}

static int ArgGetByte( ARGSTREAM* s )
{
	int rem = s->bitcount & 7;
	if( rem )
	{
		s->bitbuf >>= rem;
		s->bitcount -= rem;
	}
	if( s->bitcount>=8 )
	{
		int c = (int)(s->bitbuf & 0xFFu);
		s->bitbuf >>= 8;
		s->bitcount -= 8;
		return c;
	}
	s->bitbuf = 0;
	if( s->pos>=s->len )
	{
		ArgRefill( s );
		if( s->len<=0 )
			return EOF;
	}
	return (int)(unsigned char)s->buf[s->pos++];
}

static int ArgGetBits( ARGSTREAM* s, int n )
{
	int result;
	if( n<=0 || n>24 )
		return 0;
	while( s->bitcount<n )
	{
		if( s->pos>=s->len )
		{
			ArgRefill( s );
			if( s->len<=0 )
				break;
		}
		s->bitbuf |= ((unsigned long)(unsigned char)s->buf[s->pos++]) << s->bitcount;
		s->bitcount += 8;
	}
	if( s->bitcount<n )
	{
		s->bitbuf = 0;
		s->bitcount = 0;
		return 0;
	}
	result = (int)(s->bitbuf & ((1u << n) - 1u));
	s->bitbuf >>= n;
	s->bitcount -= n;
	return result;
}

static DWORD ArgReadBytes( ARGSTREAM* s, void* pvBuf, DWORD count )
{
	unsigned char* out = (unsigned char*)pvBuf;
	DWORD done = 0;
	int rem = s->bitcount & 7;
	if( rem )
	{
		s->bitbuf >>= rem;
		s->bitcount -= rem;
	}
	while( count>0 )
	{
		if( s->bitcount>=8 )
		{
			*out++ = (unsigned char)(s->bitbuf & 0xFFu);
			s->bitbuf >>= 8;
			s->bitcount -= 8;
			count--;
			done++;
		}
		else
		{
			int avail = s->len - s->pos;
			DWORD chunk;
			if( avail<=0 )
			{
				ArgRefill( s );
				avail = s->len;
				if( avail<=0 )
					break;
			}
			chunk = count<(DWORD)avail ? count : (DWORD)avail;
			memcpy( out,s->buf+s->pos,(size_t)chunk );
			s->pos += (int)chunk;
			out += chunk;
			count -= chunk;
			done += chunk;
		}
	}
	return done;
}

static void ArgSkipBytes( ARGSTREAM* s, DWORD count )
{
	int rem = s->bitcount & 7;
	if( rem )
	{
		s->bitbuf >>= rem;
		s->bitcount -= rem;
	}
	while( count>0 && s->bitcount>=8 )
	{
		s->bitbuf >>= 8;
		s->bitcount -= 8;
		count--;
	}
	if( count==0 )
		return;
	{
		int avail = s->len - s->pos;
		if( count<=(DWORD)avail )
		{
			s->pos += (int)count;
			return;
		}
		count -= (DWORD)avail;
		s->pos = s->len;
	}
	fseek( s->fp,(long)count,SEEK_CUR );
}

static void ArgBuildDecodeTable( TREE_ELEM* p, DWORD code, int bits, DWORD* table )
{
	if( p->bStop )
	{
		if( bits<=ARG_DECODE_BITS )
		{
			DWORD val = (DWORD)p->data | ((DWORD)bits << 16);
			DWORD step = 1u << bits;
			DWORD idx = code;
			while( idx<(DWORD)ARG_DECODE_TABLE_SIZE )
			{
				table[idx] = val;
				idx += step;
			}
		}
		return;
	}
	if( bits>=ARG_DECODE_BITS )
		return;
	ArgBuildDecodeTable( p->pChild[0],code,bits+1,table );
	ArgBuildDecodeTable( p->pChild[1],code | (1u<<bits),bits+1,table );
}

bool CArgTool::Extract( const char* fname,const char* ddir )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	FILE* arg = fopen( fname,"rb" );
	if( !arg )
		return false;

	unsigned char* inbuf = new unsigned char[ARG_BUF_SIZE];
	unsigned char* outbuf = new unsigned char[ARG_BUF_SIZE];
	DWORD* decode_table = new DWORD[ARG_DECODE_TABLE_SIZE];
	if( !inbuf || !outbuf || !decode_table )
	{
		delete [] inbuf;
		delete [] outbuf;
		delete [] decode_table;
		fclose( arg );
		return false;
	}

	ARGSTREAM stream;
	stream.fp = arg;
	stream.buf = inbuf;
	stream.pos = 0;
	stream.len = 0;
	stream.bitbuf = 0;
	stream.bitcount = 0;

	FLOOR_ELEM feElem[256];
	int c;

	while( ArgGetByte(&stream)==0 ) // ARG_START
	{
		// ヘッダ読み込み
		if( 25!=ArgReadBytes( &stream,buf,25 ) )
			break;
		char outname[MAX_PATH];
		buf[12]='\0', strcpy( outname,(char*)buf );

		WORD  time   = (buf[13])+(buf[14]<<8);
		WORD  date   = (buf[15])+(buf[16]<<8);
		DWORD orglen = (buf[17])+(buf[18]<<8)+(buf[19]<<16)+(buf[20]<<24);
		DWORD cmplen = (buf[21])+(buf[22]<<8)+(buf[23]<<16)+(buf[24]<<24);

		if (m_Endflg) { delete [] inbuf; delete [] outbuf; delete [] decode_table; fclose(arg); return true; }//追加 By Bonty
		if (!CheckStr(outname))//追加 By Bonty
		{
			ArgSkipBytes( &stream,cmplen );
			continue;
		}

		// 解凍
		FILE* out=fopen( kiutil::pathMake(outname),"wb" );
		if( !out )
		{
			ArgSkipBytes( &stream,cmplen );
			continue;
		}

		if( orglen!=0 )
		{
			if( orglen==cmplen )
			{
				DWORD remain=cmplen;
				while( remain>0 )
				{
					DWORD chunk = remain>(DWORD)ARG_BUF_SIZE ? (DWORD)ARG_BUF_SIZE : remain;
					ArgReadBytes( &stream,outbuf,chunk );
					fwrite( outbuf,1,chunk,out );
					remain-=chunk;
				}
			}
			else
			{
				int iStatus = ArgGetByte(&stream);
				if( iStatus!=-1 )
				{
					if( iStatus==0 )
					{
						c = ArgGetByte(&stream);
						if( c!=-1 )
						{
							DWORD remain=orglen;
							memset( outbuf,c,ARG_BUF_SIZE );
							while( remain>0 )
							{
								DWORD chunk = remain>(DWORD)ARG_BUF_SIZE ? (DWORD)ARG_BUF_SIZE : remain;
								fwrite( outbuf,1,chunk,out );
								remain-=chunk;
							}
						}
					}
					else
					{
						// floor(iStatus bitずつ)＊256 のテーブル読み込み
						const FLOOR_ELEM *ptrFl=feElem;
						int i,t,tmp;
						for( i=0,t=0; i!=256; i++ )
						{
							tmp=ArgGetBits(&stream,iStatus);
							if( tmp )
							{
								feElem[t].iFloor=tmp;
								feElem[t].byChar=(BYTE)i;
								t++;
							}
						}
						// ツリーを構成
						qsort(feElem,t,sizeof(FLOOR_ELEM),CompFloorElem);
						TREE_ELEM *pTree = new TREE_ELEM;
						NextFloor(0,pTree,ptrFl);
						memset(decode_table,0,ARG_DECODE_TABLE_SIZE*sizeof(DWORD));
						ArgBuildDecodeTable(pTree,0,0,decode_table);

						// Decode chunks with a 12-bit lookup table.
						DWORD* pdwTable=decode_table;
						DWORD dwBitBuf=stream.bitbuf;
						int iBitCount=stream.bitcount;
						int iBufPos=stream.pos;
						int iBufLen=stream.len;
						FILE* fpIn=stream.fp;
						DWORD remain=orglen;
						while( remain>0 )
						{
							DWORD chunk = remain>(DWORD)ARG_BUF_SIZE ? (DWORD)ARG_BUF_SIZE : remain;
							DWORD j;
							for( j=0;j<chunk;j++ )
							{
								DWORD dwEntry;
								int iCharOut;
								while( iBitCount<ARG_DECODE_BITS )
								{
									if( iBufPos>=iBufLen )
									{
										iBufLen=(int)fread(inbuf,1,ARG_BUF_SIZE,fpIn);
										iBufPos=0;
										if( iBufLen<=0 )
											break;
									}
									dwBitBuf |= ((DWORD)(unsigned char)inbuf[iBufPos++]) << iBitCount;
									iBitCount += 8;
								}
								dwEntry=pdwTable[dwBitBuf & ARG_DECODE_MASK];
								if( dwEntry!=0 )
								{
									int iBits=(int)((dwEntry>>16)&0xFF);
									iCharOut=(int)(dwEntry&0xFF);
									dwBitBuf >>= iBits;
									iBitCount -= iBits;
								}
								else
								{
									stream.bitbuf=dwBitBuf;
									stream.bitcount=iBitCount;
									stream.pos=iBufPos;
									stream.len=iBufLen;
									TREE_ELEM* p=pTree;
							while( !p->bStop ) // ツリーの一番下まで降りる
										p=p->pChild[ ArgGetBit(&stream) ];
									iCharOut=p->data;
									dwBitBuf=stream.bitbuf;
									iBitCount=stream.bitcount;
									iBufPos=stream.pos;
									iBufLen=stream.len;
								}
								outbuf[j]=(unsigned char)iCharOut;// 出力
							}
							fwrite( outbuf,1,chunk,out );
							remain-=chunk;
						}
						stream.bitbuf=dwBitBuf;
						stream.bitcount=iBitCount;
						stream.pos=iBufPos;
						stream.len=iBufLen;
						DeleteTree(pTree);
					}
				}
			}
		}

		fclose( out );
		kiutil::timeSet( outname,date,time );
	}

	delete [] inbuf;
	delete [] outbuf;
	delete [] decode_table;
	fclose( arg );
	return true;
}
