// The WinHKI (.hki) provider.

#include "stdafx.h"
#include "HkiTool.h"
#include "HkiDecode.h"
#include "kiutil.h"
#include "XacRett.h"

bool CHkiTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize > XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	(void)fname;
	return HkiCheckBuffer(hdr, siz, fsize);
}

bool CHkiTool::Extract( const char* fname, const char* ddir )
{
	HkiArchive arc;
	unsigned long i;
	const char* pass = NULL;
	(void)ddir;

	if( !HkiOpen(fname, &arc) )
		return false;

	for( i = 0; i < arc.nfile; i++ )
	{
		HkiMember* m = &arc.files[i];
		char outname[MAX_PATH];
		char* name;
		DWORD want_attr;
		bool isdir;
		int tries = 0;
		int r;

		if( m_Endflg ) break;
		lstrcpyn(outname, m->name, (int)sizeof(outname));
		if( outname[0] == '\0' ) continue;
		isdir = (m->name[0] &&
		         (m->name[strlen(m->name)-1] == '/' ||
		          m->name[strlen(m->name)-1] == '\\')) ||
		        ((m->attr & FILE_ATTRIBUTE_DIRECTORY) && m->usize == 0);
		if( !CheckStr(outname) ) continue;
		if( isdir )
		{
			size_t l = strlen(outname);
			while( l > 0 && (outname[l-1] == '\\' || outname[l-1] == '/') )
				outname[--l] = 0;
			if( outname[0] == '\0' ) continue;
		}
		name = kiutil::pathMake(outname);
		if( !name || !*name ) continue;
		if( isdir )
		{
			if( !kiutil::m_nodir ) CreateDirectory(name, NULL);
			continue;
		}

		if( arcproc )
		{
			static EXTRACTINGINFO info;
			::memset(&info, 0, sizeof(info));
			lstrcpyn(info.szSourceFileName, name,
			         (int)sizeof(info.szSourceFileName));
			if( arcproc(hWnd, Msg, ARCEXTRACT_WRITEFILE_OPEN, (WPARAM)&info) )
				continue;
		}

		for( ;; )
		{
			r = HkiExtractMember(&arc, i, name, pass);
			if( r == HKI_EXTRACT_OK ) break;
			if( r == HKI_EXTRACT_NEEDPASS || r == HKI_EXTRACT_BADPASS )
			{
				if( r == HKI_EXTRACT_BADPASS )
				{
					if( GetPasswordArg() ) break;
					if( ++tries >= 3 ) break;
				}
				pass = GetPassword();
				if( !pass || !*pass ) break;
				if( r == HKI_EXTRACT_BADPASS && GetPasswordArg() ) break;
				continue;
			}
			break;
		}
		if( r != HKI_EXTRACT_OK )
		{
			DeleteFile(name);
			HkiClose(&arc);
			return false;
		}

		kiutil::timeSet(name, (WORD)m->ddate, (WORD)m->dtime);
		want_attr = (DWORD)m->attr &
			(FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
			 FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE |
			 FILE_ATTRIBUTE_NORMAL);
		want_attr &= ~(DWORD)FILE_ATTRIBUTE_DIRECTORY;
		if( want_attr )
			SetFileAttributes(name, want_attr);
	}
	HkiClose(&arc);
	return true;
}
