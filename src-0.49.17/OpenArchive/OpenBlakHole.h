#ifndef AFX_OPENBLAKHOLE_H__BLAKHOLE_OPEN_INCLUDED__
#define AFX_OPENBLAKHOLE_H__BLAKHOLE_OPEN_INCLUDED__


#include "OpenArchive.h"
#include "../BlakHoleDecode.h"

class COpenBlakHole : public COpenArchive
{
public: //-- COpenArchive

	COpenBlakHole() : COpenArchive( )
		{
			COpenBlakHole::Opened = false;
			COpenBlakHole::Index = -1;
			arc.fp = NULL;
			arc.files = NULL;
			arc.nfile = 0;
		}
	~COpenBlakHole()
		{BhClose( &arc );}
	bool FindFirst(INDIVIDUALINFO *lpSubInfo);
	bool FindNext(INDIVIDUALINFO *lpSubInfo);
private:
	BhArchive	arc;
	int			Index;
	bool		Opened;
	bool		set_Find(INDIVIDUALINFO *lpSubInfo);
};

#endif
