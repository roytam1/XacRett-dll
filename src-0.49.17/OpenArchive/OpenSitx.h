#ifndef AFX_OPENSITX_H__SITX_OPEN_INCLUDED_
#define AFX_OPENSITX_H__SITX_OPEN_INCLUDED_

#include "OpenArchive.h"
#include "../SitxDecode.h"

class COpenSitx : public COpenArchive
{
public:
    COpenSitx() : COpenArchive() { memset(&arc,0,sizeof(arc)); idx=-1; started=false; }
    ~COpenSitx() { SitxClose(&arc); }

    bool OpenArchive(LPCSTR fname);
    bool CloseArchive();
    bool FindFirst(INDIVIDUALINFO *info);
    bool FindNext(INDIVIDUALINFO *info);

private:
    SitxArchive arc;
    int idx;
    bool started;
};

#endif
