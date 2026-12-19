#ifndef AFX_OPENHA_H__HA_OPEN_INCLUDED__
#define AFX_OPENHA_H__HA_OPEN_INCLUDED__

#include "OpenArchive.h"
#include "../HaDecode.h"

class COpenHa : public COpenArchive
{
public: //-- COpenArchive

	COpenHa() : COpenArchive( )
		{
			COpenHa::Index = -1;
			COpenHa::Opened = false;
			arc.fp = NULL;
			arc.files = NULL;
			arc.nfile = 0;
			arc.file_size = 0;
		}
	~COpenHa()
		{HaClose( &arc );}
	bool FindFirst(INDIVIDUALINFO *lpSubInfo);
	bool FindNext(INDIVIDUALINFO *lpSubInfo);
private:
	HaArchive	arc;
	long		Index;
	bool		Opened;
	bool		set_Find(INDIVIDUALINFO *lpSubInfo);
};

#endif
