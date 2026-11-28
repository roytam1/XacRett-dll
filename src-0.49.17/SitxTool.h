#ifndef AFX_SITXTOOL_H__SITX_TOOL_INCLUDED_
#define AFX_SITXTOOL_H__SITX_TOOL_INCLUDED_

#include "Tool.h"

class CSitxTool : public CTool
{
public:
    CSitxTool() : CTool("StuffItX Extract") {}

    bool IsType(const char *ext)
        { return 0==stricmp(ext,"sitx"); }
    bool Check(const char *fname, unsigned long fsize);
    bool Extract(const char *fname, const char *ddir);
};

#endif
