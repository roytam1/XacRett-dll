#ifndef AFX_HATOOL_H__HA_TOOL_INCLUDED__
#define AFX_HATOOL_H__HA_TOOL_INCLUDED__

#include "Tool.h"

// HA / LGHA (.HA) archives.  See HaDecode.h for the format.

class CHaTool : public CTool
{
public:
	CHaTool() : CTool( "HA Extract" ){}

	bool IsType( const char* ext )
		{return 0==stricmp(ext,"ha");}
	bool Check( const char* fname, unsigned long fsize );
	bool Extract( const char* fname, const char* ddir );
};

#endif
