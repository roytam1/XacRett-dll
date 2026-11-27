#include "stdafx.h"
#include "OpenSit5.h"
#include "..\Sit5Decode.h"

static void sit5_info( Sit5Entry *e, INDIVIDUALINFO *info )
{
	char name[MAX_PATH];
	lstrcpyn( name, e->name, MAX_PATH );
	if( e->resource ) lstrcat( name, ".rsrc" );
	lstrcpy( info->szFileName, name );
	info->dwOriginalSize = e->length;
	info->dwCompressedSize = e->complen;
	info->dwCRC = e->crc;
	lstrcpy( info->szAttribute, "A---W" );
	lstrcpy( info->szMode, e->encrypted ? "encrypted" : "sit5" );
	info->wDate = e->date;
	info->wTime = 0;
}

bool COpenSit5::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	Sit5Archive arc;
	int i;
	idx = -1;
	if( !Sit5Open( COpenSit5::szArcFileName, &arc, CTool::GetPasswordArg() ) )
		return false;
	for( i=0; i<arc.n; i++ )
	{
		sit5_info( &arc.entries[i], lpSubInfo );
		idx = i;
		break;
	}
	Sit5Close( &arc );
	return idx>=0;
}

bool COpenSit5::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	Sit5Archive arc;
	int i;
	if( idx<0 ) return false;
	if( !Sit5Open( COpenSit5::szArcFileName, &arc, CTool::GetPasswordArg() ) )
		return false;
	for( i=idx+1; i<arc.n; i++ )
	{
		sit5_info( &arc.entries[i], lpSubInfo );
		idx = i;
		Sit5Close( &arc );
		return true;
	}
	idx = -1;
	Sit5Close( &arc );
	return false;
}
