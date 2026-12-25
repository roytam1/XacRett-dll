#include "stdafx.h"
#include "OpenBga.h"

static bool OpenBgaSigOk( const unsigned char* p )
{
	return (p[4]=='G' && p[5]=='Z' && p[6]=='I' && p[7]=='P') ||
	       (p[4]=='B' && p[5]=='Z' && p[6]=='2' && p[7]=='\0');
}

static bool OpenBgaHeaderValid( const unsigned char* p, unsigned long avail )
{
	if( avail < 28 || !OpenBgaSigOk(p) )
		return false;
	unsigned long plen = p[24]+((unsigned long)p[25]<<8);
	unsigned long nlen = p[26]+((unsigned long)p[27]<<8);
	if( plen > 0x104 || nlen > 0x104 )
		return false;
	unsigned long total = 28 + plen + nlen;
	if( total > avail )
		return false;
	unsigned long stored = (unsigned long)p[0] + ((unsigned long)p[1]<<8) +
	                       ((unsigned long)p[2]<<16) + ((unsigned long)p[3]<<24);
	int sum = 0;
	for( unsigned long i=4; i<total; i++ )
		sum += (char)p[i];
	return stored == (unsigned long)sum;
}

static bool OpenBgaStoredMode( WORD arc_type, const char* name )
{
	if( arc_type == 2 )
		return true;
	if( arc_type != 0 || !name )
		return false;
	const char* base = name;
	const char* p;
	for( p=name; *p; p++ )
		if( *p=='\\' || *p=='/' )
			base = p+1;
	const char* dot = NULL;
	for( p=base; *p; p++ )
		if( *p=='.' )
			dot = p;
	const char* ext = dot ? dot+1 : "";
	static const char* const exts[] = {
		"arc","arj","bz2","bza","cab","gz","gza","lzh","lzs",
		"pak","rar","taz","tbz","tgz","z","zip","zoo", NULL
	};
	for( int i=0; exts[i]; i++ )
		if( 0==stricmp(ext,exts[i]) )
			return true;
	return false;
}

bool COpenBga::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	int hpos = COpenBga::FindHeader();
	if( hpos == -1 )
		return false;

	fseek( COpenBga::fp , hpos, SEEK_SET );
	return COpenBga::FindSub(lpSubInfo);
}

bool COpenBga::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return COpenBga::FindSub(lpSubInfo);
}
bool COpenBga::FindSub(INDIVIDUALINFO *lpSubInfo)
{
	BgaHeader hdr;

	if (!ReadHeader(&hdr ))
		return false;

	fseek( COpenBga::fp, ftell( COpenBga::fp ) + hdr.compressed_size, SEEK_SET );

	lpSubInfo->dwCompressedSize = hdr.compressed_size;
	lpSubInfo->dwOriginalSize = hdr.original_size;
	lpSubInfo->dwCRC = 0;
	lpSubInfo->uFlag = 0;
	lpSubInfo->uOSType = 0;
	lpSubInfo->wRatio = 0;

	lstrcpy(lpSubInfo->szAttribute ,"----W");
	if (hdr.attrib & FILE_ATTRIBUTE_READONLY)
		lpSubInfo->szAttribute[4] = 'R';
	if (hdr.attrib & FILE_ATTRIBUTE_HIDDEN)
		lpSubInfo->szAttribute[2] = 'H';
	if (hdr.attrib & FILE_ATTRIBUTE_SYSTEM)
		lpSubInfo->szAttribute[3] = 'S';
	if (hdr.attrib & FILE_ATTRIBUTE_DIRECTORY)
		lpSubInfo->szAttribute[1] = 'D';
	if (hdr.attrib & FILE_ATTRIBUTE_ARCHIVE)
		lpSubInfo->szAttribute[0] = 'A';

	if (OpenBgaStoredMode(hdr.arc_type, hdr.name))
		lstrcpy(lpSubInfo->szMode,"stored");
	else if (0==memcmp(hdr.type,"GZIP",4))
		lstrcpy(lpSubInfo->szMode,"gzip");
	else if (0==memcmp(hdr.type,"BZ2\0",4))
		lstrcpy(lpSubInfo->szMode,"bzip2");
	else
		lstrcpy(lpSubInfo->szMode,"BGA");

	lstrcpy(lpSubInfo->szFileName , hdr.name);
	lpSubInfo->wDate = hdr.date;

	double tmp1 = (double)lpSubInfo->dwOriginalSize;
	double tmp2 = (double)lpSubInfo->dwCompressedSize;
	if (lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0){
		lpSubInfo->wRatio = (WORD)((tmp2 *1000 / tmp1));
	}

	lpSubInfo->wTime = hdr.time;

	return true;
}
int COpenBga::FindHeader()
{
	long fsz = filelength(fileno(COpenBga::fp));
	if( fsz <= 0 )
		return -1;
	unsigned long siz = (unsigned long)fsz > XACR_BUFSIZE ? XACR_BUFSIZE : (unsigned long)fsz;
	unsigned char* dat = COpenBga::common_buf;

	if( siz >= 28 && OpenBgaHeaderValid( dat, siz ) )
		return 0;

	if( siz < 0x40 || dat[0] != 'M' || dat[1] != 'Z' )
		return -1;
	DWORD peoff = (DWORD)dat[0x3c] + ((DWORD)dat[0x3d]<<8) +
	              ((DWORD)dat[0x3e]<<16) + ((DWORD)dat[0x3f]<<24);
	if( peoff > siz - 4 || 0 != memcmp(dat + peoff, "PE\0\0", 4) )
		return -1;

	unsigned long limit = siz > 61439 ? 61439 : siz;
	for( unsigned long i=1; i+28 <= limit; i++ )
	{
		if( OpenBgaHeaderValid( dat+i, siz-i ) )
			return (int)i;
	}
	return -1;
}

bool COpenBga::ReadHeader(BgaHeader* hdr )
{
	unsigned char* buf = COpenBga::common_buf;
//--------------------------------------------------------------------//

	if( 28 != fread( buf,1,28,COpenBga::fp ) )
		return false;

	if( !OpenBgaSigOk(buf) )
		return false;
	unsigned long plen = buf[24]+((unsigned long)buf[25]<<8);
	unsigned long nlen = buf[26]+((unsigned long)buf[27]<<8);
	if( plen > 0x104 || nlen > 0x104 )
		return false;
	DWORD fnlen = (DWORD)(plen + nlen);
	if( fnlen != (unsigned)fread( buf+28, 1, fnlen, COpenBga::fp ) )
		return false;

	// 一応 Byte-Order-Independent に…する意味あるのかなぁ？(^^;
	hdr->checksum		 = (buf[0])+(buf[1]<<8)+
							(buf[2]<<16)+(buf[3]<<24);
	memcpy( hdr->type, buf+4, 4 );
	hdr->compressed_size = (buf[8])+(buf[9]<<8)+
							(buf[10]<<16)+(buf[11]<<24);
	hdr->original_size	 = (buf[12])+(buf[13]<<8)+
							(buf[14]<<16)+(buf[15]<<24);
	hdr->date			 = (buf[16])+(buf[17]<<8);
	hdr->time			 = (buf[18])+(buf[19]<<8);
	hdr->attrib			 = (buf[20]);
	hdr->header_type	 = (buf[21]);
	hdr->arc_type		 = (buf[22])+(buf[23]<<8);
	hdr->dir_name_len	 = (buf[24])+(buf[25]<<8);
	hdr->file_name_len	 = (buf[26])+(buf[27]<<8);

	// ファイル名( MAX_PATHまでで切ってしまう )
	int len = fnlen > MAX_PATH-1 ? MAX_PATH-1 : fnlen;
	memcpy( hdr->name, buf+28, len );
	hdr->name[ len ] = '\0';

	// チェックサム
	int sum=0;
	for( unsigned i=4; i!=28+fnlen; i++ )
		sum += (char)buf[i];
	return ( hdr->checksum == (unsigned)sum );
}
