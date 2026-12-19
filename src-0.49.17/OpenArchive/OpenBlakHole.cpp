#include "stdafx.h"
#include "OpenBlakHole.h"
#include "../Tool.h"
#include "../kiutil.h"

bool COpenBlakHole::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	// The listing shares the reader with the extractor, so the two can
	// never disagree about what is in the archive.
	if( !Opened )
	{
		Opened = true;
		if( !BhOpen( COpenBlakHole::szArcFileName, &arc ) )
		{
			return false;
		}
	}
	COpenBlakHole::Index = -1;
	return COpenBlakHole::set_Find( lpSubInfo );
}

bool COpenBlakHole::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return COpenBlakHole::set_Find( lpSubInfo );
}

bool COpenBlakHole::set_Find(INDIVIDUALINFO *lpSubInfo)
{
	BhMember* m;

	if( !arc.fp )
		return false;
	if( ++COpenBlakHole::Index >= arc.nfile )
	{
		BhClose( &arc );
		return false;
	}
	m = &arc.files[COpenBlakHole::Index];

	lstrcpyn( lpSubInfo->szFileName, m->path,
	          (int)sizeof(lpSubInfo->szFileName) );
	lpSubInfo->dwOriginalSize = m->orig;
	lpSubInfo->dwCompressedSize = m->csize;
	lpSubInfo->dwCRC = m->crc;
	lpSubInfo->wDate = m->ddate;
	lpSubInfo->wTime = m->dtime;
	lpSubInfo->uOSType = 0;

	lstrcpy( lpSubInfo->szAttribute, "----W" );
	if( m->attr & FILE_ATTRIBUTE_READONLY )
		lpSubInfo->szAttribute[4] = 'R';
	if( m->attr & FILE_ATTRIBUTE_HIDDEN )
		lpSubInfo->szAttribute[2] = 'H';
	if( m->attr & FILE_ATTRIBUTE_SYSTEM )
		lpSubInfo->szAttribute[3] = 'S';
	if( m->attr & FILE_ATTRIBUTE_DIRECTORY )
		lpSubInfo->szAttribute[1] = 'D';
	if( m->attr & FILE_ATTRIBUTE_ARCHIVE )
		lpSubInfo->szAttribute[0] = 'A';

	{
		double tmp1 = (double)lpSubInfo->dwOriginalSize;
		double tmp2 = (double)lpSubInfo->dwCompressedSize;
		if( lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0 )
			lpSubInfo->wRatio = (WORD)( tmp2 * 1000 / tmp1 );
	}

	if( m->method == BH_METHOD_STORE )
		lstrcpy( lpSubInfo->szMode, "stored" );
	else if( m->method == BH_METHOD_DEFLATE )
		lstrcpy( lpSubInfo->szMode, "deflate" );
	else
		lstrcpy( lpSubInfo->szMode, "?" );

	return true;
}
