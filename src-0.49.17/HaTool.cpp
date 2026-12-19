// The HA / LGHA (.HA) provider.

#include "stdafx.h"
#include "HaTool.h"
#include "HaDecode.h"
#include "kiutil.h"
#include "XacRett.h"

bool CHaTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize > XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	(void)fname;
	return HaCheckBuffer(hdr, siz, fsize);
}

bool CHaTool::Extract( const char* fname, const char* ddir )
{
	HaArchive arc;
	unsigned long i;
	(void)ddir;

	if( !HaOpen(fname, &arc) )
		return false;

	// Special entries (method 0x2f) are reserved in the format and not
	// produced by LGHA.  Refuse the archive up front rather than leaving
	// a partially extracted tree.
	for( i = 0; i < arc.nfile; i++ )
	{
		if( arc.files[i].is_special )
		{
			HaClose(&arc);
			return false;
		}
	}

	for( i = 0; i < arc.nfile; i++ )
	{
		HaMember* m = &arc.files[i];
		char outname[MAX_PATH];
		char* name;

		if( m_Endflg ) break;
		lstrcpyn(outname, m->name, (int)sizeof(outname));
		if( outname[0] == '\0' ) continue;
		if( !CheckStr(outname) ) continue;

		if( m->isdir )
		{
			size_t l = strlen(outname);
			while( l > 0 && (outname[l-1] == '\\' || outname[l-1] == '/') )
				outname[--l] = 0;
			if( outname[0] == '\0' ) continue;
			name = kiutil::pathMake(outname);
			if( !name || !*name ) continue;
			if( !kiutil::m_nodir ) CreateDirectory(name, NULL);
			continue;
		}

		name = kiutil::pathMake(outname);
		if( !name || !*name ) continue;

		if( arcproc )
		{
			static EXTRACTINGINFO info;
			::memset(&info, 0, sizeof(info));
			lstrcpyn(info.szSourceFileName, name,
			         (int)sizeof(info.szSourceFileName));
			if( arcproc(hWnd, Msg, ARCEXTRACT_WRITEFILE_OPEN, (WPARAM)&info) )
				continue;
		}

		if( !HaExtractMember(&arc, i, name) )
		{
			DeleteFile(name);
			HaClose(&arc);
			return false;
		}

		kiutil::timeSet(name, (WORD)m->ddate, (WORD)m->dtime);
		{
			DWORD want_attr = (DWORD)m->attr &
				(FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
				 FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE |
				 FILE_ATTRIBUTE_NORMAL);
			want_attr &= ~(DWORD)FILE_ATTRIBUTE_DIRECTORY;
			if( want_attr )
				SetFileAttributes(name, want_attr);
		}
	}
	HaClose(&arc);
	return true;
}
