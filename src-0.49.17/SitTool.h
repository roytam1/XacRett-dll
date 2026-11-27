#ifndef AFX_SITTOOL_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F2__INCLUDED_
#define AFX_SITTOOL_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F2__INCLUDED_

#include "Tool.h"

class CSitTool : public CTool
{
public:
	CSitTool() : CTool( "StuffIt Extract" ){}

	bool IsType( const char* ext )
		{return 0==stricmp(ext,"sit");}

	bool Check( const char* fname, unsigned long fsize );
	bool Extract( const char* fname, const char* ddir );
};

#endif
