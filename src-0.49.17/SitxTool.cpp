// StuffItX provider. See SitxDecode.h for the shared container/codec reader.

#include "stdafx.h"
#include "SitxTool.h"
#include "SitxDecode.h"
#include "XacRett.h"

struct SitxFileOut
{
    FILE *fp;
};

static int sitx_file_write( void *ctx, const BYTE *buf, int len )
{
    SitxFileOut *o=(SitxFileOut*)ctx;
    if( !o->fp || len<0 ) return 0;
    return len==0 || fwrite(buf,1,len,o->fp)==(size_t)len;
}

/* Mirror CTool::CheckStr's pure selection rule, including its empty-first-
   wildcard means all convention. Callbacks remain in CheckStr itself. */
static bool sitx_selected( std::vector<std::string> *w, const char *name )
{
    if( !w || w->empty() || (*w)[0].empty() ) return true;
    for( std::vector<std::string>::iterator it=w->begin(); it!=w->end(); ++it )
        if( kiutil::StrMatch(it->c_str(),name) ) return true;
    return false;
}

struct SitxStreamCache
{
    char path[MAX_PATH];
    bool ready;
    bool failed;
    SitxStreamCache() { path[0]=0; ready=false; failed=false; }
    ~SitxStreamCache() { if( path[0] ) DeleteFileA(path); }
};

static bool sitx_cache_stream( const SitxArchive *arc, int stream,
                               SitxStreamCache *cache )
{
    FILE *fp;
    SitxFileOut out;
    bool ok;
    SitxStreamCache *entry=cache+stream;
    if( entry->ready ) return true;
    if( entry->failed ) return false;
    if( !GetTempFileNameA(".","SXS",0,entry->path) )
    {
        entry->failed=true;
        return false;
    }
    fp=fopen(entry->path,"wb");
    if( !fp )
    {
        DeleteFileA(entry->path);
        entry->path[0]=0;
        entry->failed=true;
        return false;
    }
    out.fp=fp;
    ok=SitxDecodeStream(arc,stream,sitx_file_write,&out);
    if( fclose(fp)!=0 ) ok=false;
    if( !ok )
    {
        DeleteFileA(entry->path);
        entry->path[0]=0;
        entry->failed=true;
        return false;
    }
    entry->ready=true;
    return true;
}

static bool sitx_copy_slice( FILE *out, FILE *in, DWORD offset, DWORD size )
{
    BYTE buf[65536];
    if( fseek(in,(long)offset,SEEK_SET)!=0 ) return false;
    while( size )
    {
        DWORD take=size>sizeof(buf) ? sizeof(buf) : size;
        if( fread(buf,1,take,in)!=take || fwrite(buf,1,take,out)!=take )
            return false;
        size-=take;
    }
    return true;
}

static void sitx_set_time( const char *path, const SitxEntry *e )
{
    HANDLE h;
    FILETIME ctime, mtime;
    if( !e->has_ctime && !e->has_mtime ) return;
    h=CreateFile(path,FILE_WRITE_ATTRIBUTES,
                 FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,
                 FILE_FLAG_BACKUP_SEMANTICS,NULL);
    if( h==INVALID_HANDLE_VALUE ) return;
    if( e->has_ctime )
    {
        ctime.dwLowDateTime=(DWORD)(e->ctime&0xffffffffu);
        ctime.dwHighDateTime=(DWORD)(e->ctime>>32);
    }
    if( e->has_mtime )
    {
        mtime.dwLowDateTime=(DWORD)(e->mtime&0xffffffffu);
        mtime.dwHighDateTime=(DWORD)(e->mtime>>32);
    }
    SetFileTime(h,e->has_ctime?&ctime:NULL,NULL,e->has_mtime?&mtime:NULL);
    CloseHandle(h);
}

bool CSitxTool::Check( const char* fname, unsigned long fsize )
{
    SitxArchive arc;
    bool ok;
    if( fsize<8 || memcmp(CTool::common_buf,"StuffIt!",8)!=0 ) return false;
    ok=SitxOpen(fname,&arc,NULL);
    if( ok ) SitxClose(&arc);
    return ok;
}

bool CSitxTool::Extract( const char* fname, const char* ddir )
{
    SitxArchive arc;
    SitxStreamCache *cache=NULL;
    bool *seenStreams=NULL;
    std::vector<std::string> directoryTimes;
    std::vector<int> directoryIndices;
    unsigned __int64 totalOutput=0, cacheBytes=0;
    bool ok=true;
    int i;
    (void)ddir;

    if( !SitxOpen(fname,&arc,NULL) ) return false;
    /* The validated prefix is useful for listing, but unsupported recovery or
       redundancy data must never yield a successful partial extraction. */
    if( !arc.complete ) { SitxClose(&arc); return false; }

    if( arc.stream_count )
    {
        seenStreams=new bool[arc.stream_count];
        if( !seenStreams ) { SitxClose(&arc); return false; }
        memset(seenStreams,0,sizeof(bool)*arc.stream_count);
    }

    /* Refuse unsupported selected members and cap aggregate output/decode work
       before creating any output. */
    for( i=0; i<arc.count; i++ )
    {
        SitxEntry *e=&arc.entries[i];
        char name[MAX_PATH];
        if( !SitxEntryNameAnsi(e,name,sizeof(name)) )
        {
            delete [] seenStreams;
            SitxClose(&arc);
            return false;
        }
        if( !sitx_selected(wildcard,name) ) continue;
        if( !SitxEntrySupported(&arc,e) )
        {
            delete [] seenStreams;
            SitxClose(&arc);
            return false;
        }
        if( e->directory ) continue;
        if( (unsigned __int64)e->size>SITX_MAX_TOTAL_OUTPUT-totalOutput )
        {
            delete [] seenStreams;
            SitxClose(&arc);
            return false;
        }
        totalOutput+=e->size;
        if( e->stream>=0 && !seenStreams[e->stream] )
        {
            DWORD streamSize=arc.streams[e->stream].actualsize;
            if( (unsigned __int64)streamSize>SITX_MAX_CACHE_BYTES-cacheBytes )
            {
                delete [] seenStreams;
                SitxClose(&arc);
                return false;
            }
            cacheBytes+=streamSize;
            seenStreams[e->stream]=true;
        }
    }
    delete [] seenStreams;

    if( arc.stream_count )
    {
        cache=new SitxStreamCache[arc.stream_count];
        if( !cache ) { SitxClose(&arc); return false; }
    }

    for( i=0; i<arc.count; i++ )
    {
        SitxEntry *e=&arc.entries[i];
        char outname[MAX_PATH], tmp[MAX_PATH], dir[MAX_PATH];
        char *name;
        char *slash;
        FILE *streamFile=NULL;
        bool decoded;

        if( m_Endflg ) { ok=false; break; }
        if( !SitxEntryNameAnsi(e,outname,sizeof(outname)) )
        {
            ok=false;
            continue;
        }
        if( !CheckStr(outname) ) continue;
        if( m_Endflg ) { ok=false; break; }
        name=kiutil::pathMake(outname);

        if( e->directory )
        {
            if( !CreateDirectory(name,NULL) )
            {
                DWORD err=GetLastError();
                DWORD attrs=GetFileAttributes(name);
                if( err!=ERROR_ALREADY_EXISTS || attrs==(DWORD)-1 ||
                    !(attrs&FILE_ATTRIBUTE_DIRECTORY) )
                    ok=false;
                else
                {
                    directoryTimes.push_back(name);
                    directoryIndices.push_back(i);
                }
            }
            else
            {
                directoryTimes.push_back(name);
                directoryIndices.push_back(i);
            }
            continue;
        }

        lstrcpyn(dir,name,MAX_PATH);
        slash=strrchr(dir,'\\');
        if( !slash ) slash=strrchr(dir,'/');
        if( slash )
        {
            if( slash==dir ) slash[1]=0;
            else *slash=0;
        }
        else lstrcpy(dir,".");
        if( !GetTempFileNameA(dir,"SX",0,tmp) )
        {
            ok=false;
            continue;
        }

        {
            FILE *member=fopen(tmp,"wb");
            if( !member ) { DeleteFileA(tmp); ok=false; continue; }
            if( e->stream>=0 )
            {
                if( !sitx_cache_stream(&arc,e->stream,cache) )
                    decoded=false;
                else
                {
                    streamFile=fopen(cache[e->stream].path,"rb");
                    decoded=streamFile && sitx_copy_slice(member,streamFile,
                                                          e->solid_offset,e->size);
                    if( streamFile ) fclose(streamFile);
                }
            }
            else decoded=true; /* fork-less empty file */
            if( fclose(member)!=0 ) decoded=false;
        }
        if( !decoded )
        {
            DeleteFileA(tmp);
            ok=false;
            continue;
        }
        sitx_set_time(tmp,e);

        if( arcproc )
        {
            EXTRACTINGINFO info;
            memset(&info,0,sizeof(info));
            lstrcpyn(info.szSourceFileName,name,MAX_PATH);
            if( arcproc(hWnd,Msg,ARCEXTRACT_WRITEFILE_OPEN,(WPARAM)&info) )
            {
                DeleteFileA(tmp);
                continue;
            }
        }
        if( !MoveFileExA(tmp,name,MOVEFILE_REPLACE_EXISTING) )
        {
            DeleteFileA(tmp);
            ok=false;
        }
    }

    /* Directory times are applied after all children exist. */
    for( i=(int)directoryIndices.size()-1; i>=0; --i )
        sitx_set_time(directoryTimes[i].c_str(),&arc.entries[directoryIndices[i]]);

    if( cache ) delete [] cache;
    SitxClose(&arc);
    return ok;
}
