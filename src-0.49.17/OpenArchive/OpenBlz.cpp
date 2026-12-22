#include "stdafx.h"
#include "OpenBlz.h"

#if CHAR_BIT == 8
# define octet(v) ((byte) (v))
#else
# define octet(v) ((v) & 0x00ffu)
#endif

bool COpenBlz::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	// LongFileNameŽæ“¾
	WIN32_FIND_DATA find;
	HANDLE h = FindFirstFile( COpenBlz::szArcFileName,&find );
	if( h==INVALID_HANDLE_VALUE )
		return false;
	
	FindClose( h );
	kiutil::getOriginalName( lpSubInfo->szFileName,find.cFileName,
			0==stricmp(kiutil::pathExt(find.cFileName),"blz") ? NULL : "unblz" );
	lstrcpy(lpSubInfo->szAttribute ,"A---");//‰½‚©“ä^^;

	unsigned char* buf=COpenBlz::common_buf;
	int big_endian;
	if (fread( buf,1,24,fp) != 24) return false;
	if (buf[0] != 0x62 || buf[1] != 0x6C ||
	    buf[2] != 0x7A || buf[3] != 0x1A)
		return false;
	if (get_uint32(buf + 1*4, 0) == 1)
		big_endian = 0;
	else if (get_uint32(buf + 1*4, 1) == 1)
		big_endian = 1;
	else
		return false;

	lpSubInfo->dwCompressedSize=get_uint32(buf + 2*4, big_endian);
	lpSubInfo->dwOriginalSize=get_uint32(buf + 4*4, big_endian);
	lpSubInfo->dwCRC=get_uint32(buf + 4*5, big_endian);

	double tmp1 = (double)lpSubInfo->dwOriginalSize;
	double tmp2 = (double)lpSubInfo->dwCompressedSize;
	if (lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0){
		lpSubInfo->wRatio = (WORD)((tmp2 *1000 / tmp1));
	}
	lstrcpy(lpSubInfo->szMode,"BLZ");

	return true;
}

bool COpenBlz::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return false;
}

unsigned long COpenBlz::get_uint32(const byte *p, int big_endian)
{
    if (big_endian)
    {
        return ((unsigned long) octet(p[0]) << 24) |
               ((unsigned long) octet(p[1]) << 16) |
               ((unsigned long) octet(p[2]) <<  8) |
               ((unsigned long) octet(p[3])      );
    }
    return ((unsigned long) octet(p[3]) << 24) |
           ((unsigned long) octet(p[2]) << 16) |
           ((unsigned long) octet(p[1]) <<  8) |
           ((unsigned long) octet(p[0])      );
}