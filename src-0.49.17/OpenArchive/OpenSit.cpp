#include "stdafx.h"
#include "OpenSit.h"
#include "..\StuffIt.h"

static const char* sitModeName( BYTE method )
{
	switch( method & 0x0F )
	{
	case 0: return "stored";
	case 1: return "rle90";
	case 2: return "lzw";
	case 3: return "stuffit-huff";
	case 5: return "lzh";
	case 13: return "lz+huff";
	case 15: return "arsenic";
	}
	return "?";
}

bool COpenSit::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	SitArchive arc;
	int i;
	idx = -1;

	if( !SitOpen( COpenSit::szArcFileName, &arc ) )
		return false;
	for( i=0; i<arc.n; i++ )
	{
		const SitEntry *e = &arc.entries[i];
		char name[MAX_PATH];
		lstrcpyn( name, e->name, MAX_PATH );
		if( e->resource ) lstrcat( name, ".rsrc" );
		lstrcpy( lpSubInfo->szFileName, name );
		lpSubInfo->dwOriginalSize = e->length;
		lpSubInfo->dwCompressedSize = e->complen;
		lpSubInfo->dwCRC = e->crc;
		lstrcpy( lpSubInfo->szAttribute, "A---W" );
		lstrcpy( lpSubInfo->szMode, sitModeName(e->method) );
		lpSubInfo->wDate = e->date;
		lpSubInfo->wTime = 0;
		idx = i;
		break;
	}
	SitClose( &arc );
	return idx>=0;
}

bool COpenSit::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	SitArchive arc;
	int i;
	if( idx<0 ) return false;
	if( !SitOpen( COpenSit::szArcFileName, &arc ) )
		return false;
	for( i=idx+1; i<arc.n; i++ )
	{
		const SitEntry *e = &arc.entries[i];
		char name[MAX_PATH];
		lstrcpyn( name, e->name, MAX_PATH );
		if( e->resource ) lstrcat( name, ".rsrc" );
		lstrcpy( lpSubInfo->szFileName, name );
		lpSubInfo->dwOriginalSize = e->length;
		lpSubInfo->dwCompressedSize = e->complen;
		lpSubInfo->dwCRC = e->crc;
		lstrcpy( lpSubInfo->szAttribute, "A---W" );
		lstrcpy( lpSubInfo->szMode, sitModeName(e->method) );
		lpSubInfo->wDate = e->date;
		lpSubInfo->wTime = 0;
		idx = i;
		SitClose( &arc );
		return true;
	}
	idx = -1;
	SitClose( &arc );
	return false;
}
