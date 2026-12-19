// The BlakHole (.bh) provider.  See BlakHoleDecode.h for the format.

#include "stdafx.h"
#include "BlakHoleTool.h"
#include "BlakHoleDecode.h"
#include "kiutil.h"
#include "XacRett.h"

bool CBlakHoleTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize > XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	unsigned long off;
	(void)fname;

	return BhCheckBuffer( hdr, siz, fsize, &off );
}

bool CBlakHoleTool::Extract( const char* fname, const char* ddir )
{
	BhArchive arc;
	const char* pass = NULL;
	int i;
	(void)ddir;

	if( !BhOpen( fname, &arc ) )
		return false;

	for( i = 0; i < arc.nfile; i++ )
	{
		BhMember* m = &arc.files[i];
		char outname[MAX_PATH];
		char* name;

		if( m_Endflg )
			break;

		lstrcpyn( outname, m->path, (int)sizeof(outname) );
		if( outname[0] == '\0' )
			continue;

		if( !CheckStr( outname ) )
			continue;

		name = kiutil::pathMake( outname );
		if( !name || !*name )
			continue;

		// Directory entries are rare (the creator only emits files) but
		// some archives may carry them; create the directory, not a file.
		if( ( m->attr & FILE_ATTRIBUTE_DIRECTORY ) &&
		    m->orig == 0 && m->method == BH_METHOD_STORE )
		{
			CreateDirectory( name, NULL );
			continue;
		}

		if( m->encrypted && pass == NULL )
			pass = GetPassword();
		if( m->encrypted && ( pass == NULL || *pass == '\0' ) )
		{
			BhClose( &arc );
			return false;
		}

		if( arcproc )
		{
			static EXTRACTINGINFO info;
			::memset( &info, 0, sizeof(info) );
			lstrcpy( info.szSourceFileName, name );
			if( arcproc( hWnd, Msg, ARCEXTRACT_WRITEFILE_OPEN, (WPARAM)&info ) )
				continue;	// the file is kept
		}

		if( !BhExtract( &arc, i, name, pass ) )
		{
			// A bad password, a bad CRC or a truncated stream must not
			// leave a partial file behind.
			DeleteFile( name );
			BhClose( &arc );
			return false;
		}

		kiutil::timeSet( name, m->ddate, m->dtime );
		if( m->attr )
			SetFileAttributes( name,
				(DWORD)m->attr & ~(DWORD)FILE_ATTRIBUTE_DIRECTORY );
	}
	BhClose( &arc );
	return true;
}
