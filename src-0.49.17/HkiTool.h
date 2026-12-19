#ifndef AFX_HKITOOL_H__HKI_TOOL_INCLUDED__
#define AFX_HKITOOL_H__HKI_TOOL_INCLUDED__

#include "Tool.h"

// WinHKI (.hki) archives.  See HkiDecode.h for the format.

class CHkiTool : public CTool
{
public:
	CHkiTool() : CTool( "HKI Extract" ){}

	bool IsType( const char* ext )
		{return 0==stricmp(ext,"hki");}
	bool Check( const char* fname, unsigned long fsize );
	bool Extract( const char* fname, const char* ddir );
};

#endif
