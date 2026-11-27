#include "stdafx.h"
#include "SitTool.h"
#include "StuffIt.h"

bool CSitTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	if( siz<SIT_HEADER_SIZE ) return false;
	if( memcmp( hdr, "SIT!", 4 )!=0 || memcmp( hdr+10, "rLau", 4 )!=0 )
		return false;
	{
		SitArchive arc;
		bool ok = SitOpen( fname, &arc );
		if( ok ) SitClose( &arc );
		return ok;
	}
}

bool CSitTool::Extract( const char* fname, const char* ddir )
{
	SitArchive arc;
	int i;
	bool ok = true;
	(void)ddir;

	if( !SitOpen( fname, &arc ) ) return false;
	for( i=0; i<arc.n; i++ )
	{
		SitEntry *e = &arc.entries[i];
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
		if( !SitDecodeFork( &arc, e, buf ) )
			{ delete [] buf; ok = false; continue; }
		out = fopen( name, "wb" );
		if( !out )
			{ delete [] buf; ok = false; continue; }
		if( e->length ) fwrite( buf, 1, e->length, out );
		fclose( out );
		delete [] buf;
	}
	SitClose( &arc );
	return ok;
}
