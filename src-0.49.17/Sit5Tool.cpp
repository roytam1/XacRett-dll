#include "stdafx.h"
#include "Sit5Tool.h"
#include "Sit5Decode.h"

bool CSit5Tool::Check( const char* fname, unsigned long fsize )
{
	Sit5Archive arc;
	bool ok;
	(void)fsize;
	ok = Sit5Open( fname, &arc, GetPasswordArg() );
	if( ok ) Sit5Close( &arc );
	return ok;
}

bool CSit5Tool::Extract( const char* fname, const char* ddir )
{
	Sit5Archive arc;
	const char *pw = GetPasswordArg();
	int i;
	bool ok = true;
	(void)ddir;

	if( !Sit5Open( fname, &arc, pw ) ) return false;
	if( arc.crypted && !pw )
	{
		pw = GetPassword();
		Sit5Close( &arc );
		if( !pw || !Sit5Open( fname, &arc, pw ) ) return false;
	}
	for( i=0; i<arc.n; i++ )
	{
		Sit5Entry *e = &arc.entries[i];
		char outname[MAX_PATH];
		char *name;
		BYTE *buf;
		FILE *out;

		if( m_Endflg ) { ok = false; break; }
		lstrcpyn( outname, e->name, MAX_PATH );
		if( e->resource ) lstrcat( outname, ".rsrc" );
		if( !CheckStr( outname ) ) continue;
		name = kiutil::pathMake( outname );
		buf = new BYTE[e->length ? e->length : 1];
		if( !Sit5DecodeFork( &arc, e, buf ) )
			{ delete [] buf; ok = false; continue; }
		out = fopen( name, "wb" );
		if( !out ) { delete [] buf; ok = false; continue; }
		if( e->length ) fwrite( buf, 1, e->length, out );
		fclose( out );
		delete [] buf;
	}
	Sit5Close( &arc );
	return ok;
}
