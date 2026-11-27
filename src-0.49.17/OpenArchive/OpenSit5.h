#ifndef AFX_OPENSIT5_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F6__INCLUDED_
#define AFX_OPENSIT5_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F6__INCLUDED_

#include "OpenArchive.h"

class COpenSit5 : public COpenArchive
{
public:
	COpenSit5() : COpenArchive() {};
	bool FindFirst(INDIVIDUALINFO *lpSubInfo);
	bool FindNext(INDIVIDUALINFO *lpSubInfo);
private:
	int idx;
};

#endif
