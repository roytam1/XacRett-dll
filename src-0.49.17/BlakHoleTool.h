#ifndef AFX_BLAKHOLETOOL_H__BLAKHOLE_TOOL_INCLUDED__
#define AFX_BLAKHOLETOOL_H__BLAKHOLE_TOOL_INCLUDED__

#include "Tool.h"

// The BlakHole (.bh) member archives of ZipTV (ARCCOMP / ARCEXT).
// See BlakHoleDecode.h for the format.

class CBlakHoleTool : public CTool
{
public:
	CBlakHoleTool() : CTool( "BlakHole Extract" ){}

	bool IsType( const char* ext )
		{return 0==stricmp(ext,"bh");}
	bool Check( const char* fname, unsigned long fsize );
	bool Extract( const char* fname, const char* ddir );
};

#endif
