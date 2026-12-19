#include "stdafx.h"
#include "OpenHki.h"
#include "../Tool.h"
#include "../kiutil.h"

bool COpenHki::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	if( !Opened )
	{
		Opened = true;
		if( !HkiOpen(COpenHki::szArcFileName, &arc) )
			return false;
	}
	COpenHki::Index = -1;
	return COpenHki::set_Find(lpSubInfo);
}

bool COpenHki::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return COpenHki::set_Find(lpSubInfo);
}

bool COpenHki::set_Find(INDIVIDUALINFO *lpSubInfo)
{
	HkiMember* m;
	if( !arc.fp ) return false;
	if( ++COpenHki::Index >= (long)arc.nfile )
	{
		HkiClose(&arc);
		return false;
	}
	m = &arc.files[COpenHki::Index];

	lstrcpyn(lpSubInfo->szFileName, m->name,
	         (int)sizeof(lpSubInfo->szFileName));
	lpSubInfo->dwOriginalSize = m->usize;
	lpSubInfo->dwCompressedSize = m->csize;
	lpSubInfo->dwCRC = m->crc;
	lpSubInfo->wDate = m->ddate;
	lpSubInfo->wTime = m->dtime;
	lpSubInfo->uOSType = 0;

	lstrcpy(lpSubInfo->szAttribute, "----W");
	if( m->attr & FILE_ATTRIBUTE_READONLY )
		lpSubInfo->szAttribute[4] = 'R';
	if( m->attr & FILE_ATTRIBUTE_HIDDEN )
		lpSubInfo->szAttribute[2] = 'H';
	if( m->attr & FILE_ATTRIBUTE_SYSTEM )
		lpSubInfo->szAttribute[3] = 'S';
	if( m->attr & FILE_ATTRIBUTE_DIRECTORY )
		lpSubInfo->szAttribute[1] = 'D';
	if( m->name[0] &&
	    (m->name[strlen(m->name)-1] == '/' ||
	     m->name[strlen(m->name)-1] == '\\') )
		lpSubInfo->szAttribute[1] = 'D';
	if( m->attr & FILE_ATTRIBUTE_ARCHIVE )
		lpSubInfo->szAttribute[0] = 'A';

	{
		double tmp1 = (double)lpSubInfo->dwOriginalSize;
		double tmp2 = (double)lpSubInfo->dwCompressedSize;
		if( lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0 )
			lpSubInfo->wRatio = (WORD)(tmp2 * 1000 / tmp1);
	}

	lstrcpyn(lpSubInfo->szMode, HkiMethodName(m->method),
	         (int)sizeof(lpSubInfo->szMode));
	return true;
}
