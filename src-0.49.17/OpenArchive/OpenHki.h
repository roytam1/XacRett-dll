#ifndef AFX_OPENHKI_H__HKI_OPEN_INCLUDED__
#define AFX_OPENHKI_H__HKI_OPEN_INCLUDED__

#include "OpenArchive.h"
#include "../HkiDecode.h"

class COpenHki : public COpenArchive
{
public: //-- COpenArchive

	COpenHki() : COpenArchive( )
		{
			COpenHki::Index = -1;
			COpenHki::Opened = false;
			arc.fp = NULL;
			arc.files = NULL;
			arc.nfile = 0;
			arc.file_size = 0;
		}
	~COpenHki()
		{HkiClose( &arc );}
	bool FindFirst(INDIVIDUALINFO *lpSubInfo);
	bool FindNext(INDIVIDUALINFO *lpSubInfo);
private:
	HkiArchive	arc;
	long		Index;
	bool		Opened;
	bool		set_Find(INDIVIDUALINFO *lpSubInfo);
};

#endif
