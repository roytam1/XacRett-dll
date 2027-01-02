#ifndef AFX_ZOOTOOL_H__2AF16500_3F00_11D4_8D96_F49A4FA73435__INCLUDED_
#define AFX_ZOOTOOL_H__2AF16500_3F00_11D4_8D96_F49A4FA73435__INCLUDED_

#include "Tool.h"

//
// ZOO 2.x extractor.
// Original format by Rahul Dhesi (Zoo 2.10); parsing and CRC layout
// follow the current reference decoder.
//
class CZooTool : public CTool
{
public:
	CZooTool() : CTool( "Zoo Extract" ){}

	bool IsType( const char* ext )
		{return 0==stricmp(ext,"zoo");}

	bool Check( const char* fname, unsigned long fsize );
	bool Extract( const char* fname, const char* ddir );
};

#endif
