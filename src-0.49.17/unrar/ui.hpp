#ifndef _RAR_UI_
#define _RAR_UI_

// UIERROR_ - error message;
// UIMSG_   - informational message;
// UIWAIT_  - message waiting for user confirmation;
// UIEVENT_ - if simple message is not enough;

enum UIMESSAGE_CODE {
  UIERROR_SYSERRMSG, UIERROR_GENERALERRMSG, UIERROR_INCERRCOUNT,
  UIERROR_CHECKSUM, UIERROR_CHECKSUMENC, UIERROR_CHECKSUMPACKED,
  UIERROR_BADPSW, UIERROR_MEMORY, UIERROR_FILEOPEN, UIERROR_FILECREATE,
  UIERROR_FILECLOSE, UIERROR_FILESEEK, UIERROR_FILEREAD, UIERROR_FILEWRITE,
  UIERROR_FILEDELETE, UIERROR_RECYCLEFAILED, UIERROR_FILERENAME,
  UIERROR_FILEATTR, UIERROR_FILECOPY, UIERROR_FILECOPYHINT,
  UIERROR_DIRCREATE, UIERROR_SLINKCREATE, UIERROR_HLINKCREATE,
  UIERROR_NOLINKTARGET, UIERROR_NEEDADMIN, UIERROR_ARCBROKEN,
  UIERROR_HEADERBROKEN, UIERROR_MHEADERBROKEN, UIERROR_FHEADERBROKEN,
  UIERROR_SUBHEADERBROKEN, UIERROR_SUBHEADERUNKNOWN,
  UIERROR_SUBHEADERDATABROKEN, UIERROR_RRDAMAGED, UIERROR_UNKNOWNMETHOD,
  UIERROR_UNKNOWNENCMETHOD, UIERROR_RENAMING, UIERROR_NEWERRAR,
  UIERROR_NOTSFX, UIERROR_OLDTOSFX,UIERROR_WRONGSFXVER, 
  UIERROR_HEADENCMISMATCH, UIERROR_DICTOUTMEM,UIERROR_EXTRDICTOUTMEM,
  UIERROR_USESMALLERDICT, UIERROR_MODIFYUNKNOWN, UIERROR_MODIFYOLD,
  UIERROR_MODIFYLOCKED, UIERROR_MODIFYVOLUME, UIERROR_NOTVOLUME,
  UIERROR_NOTFIRSTVOLUME, UIERROR_RECVOLLIMIT, UIERROR_RECVOLDIFFSETS,
  UIERROR_RECVOLALLEXIST, UIERROR_RECVOLFOUND, UIERROR_RECONSTRUCTING,
  UIERROR_RECVOLCANNOTFIX, UIERROR_RECVOLEXTRLIMIT, UIERROR_OPFAILED,
  UIERROR_UNEXPEOF, UIERROR_TRUNCSERVICE, UIERROR_BADARCHIVE,
  UIERROR_CMTBROKEN, UIERROR_INVALIDNAME, UIERROR_NEWRARFORMAT,
  UIERROR_NOTSUPPORTED, UIERROR_ENCRNOTSUPPORTED, UIERROR_RARZIPONLY,
  UIERROR_REPAIROLDFORMAT, UIERROR_NOFILESREPAIRED, UIERROR_NOFILESTOADD,
  UIERROR_NOFILESTODELETE, UIERROR_NOFILESTOEXTRACT, UIERROR_MISSINGVOL,
  UIERROR_NEEDPREVVOL, UIERROR_UNKNOWNEXTRA, UIERROR_CORRUPTEXTRA,
  UIERROR_NTFSREQUIRED, UIERROR_ZIPVOLSFX, UIERROR_FILERO,
  UIERROR_TOOLARGESFX, UIERROR_NOZIPSFX, UIERROR_NEEEDSFX64, UIERROR_EMAIL,
  UIERROR_ACLGET, UIERROR_ACLBROKEN, UIERROR_ACLUNKNOWN, UIERROR_ACLSET,
  UIERROR_STREAMBROKEN, UIERROR_STREAMUNKNOWN, UIERROR_INCOMPATSWITCH,
  UIERROR_PATHTOOLONG, UIERROR_DIRSCAN, UIERROR_UOWNERGET,
  UIERROR_UOWNERBROKEN, UIERROR_UOWNERGETOWNERID, UIERROR_UOWNERGETGROUPID,
  UIERROR_UOWNERSET, UIERROR_ULINKREAD, UIERROR_ULINKEXIST,
  UIERROR_OPENPRESERVEATIME, UIERROR_READERRTRUNCATED, UIERROR_READERRCOUNT,
  UIERROR_DIRNAMEEXISTS, UIERROR_TRUNCPSW, UIERROR_ADJUSTVALUE,
  UIERROR_SKIPUNSAFELINK, UIERROR_AMBIGUOUSDATA, UIERROR_OUTDATALIMIT,
  UIERROR_MAXMEMORY,UIERROR_MAXWRITE,UIERROR_MAXRUNTIME,

  UIMSG_FIRST,
  UIMSG_STRING, UIMSG_BUILD, UIMSG_RRSEARCH, UIMSG_ANALYZEFILEDATA,
  UIMSG_RRFOUND, UIMSG_RRNOTFOUND, UIMSG_RRDAMAGED, UIMSG_BLOCKSRECOVERED,
  UIMSG_COPYINGDATA, UIMSG_AREADAMAGED, UIMSG_SECTORDAMAGED,
  UIMSG_SECTORRECOVERED, UIMSG_SECTORNOTRECOVERED, UIMSG_FOUND,
  UIMSG_CORRECTINGNAME, UIMSG_BADARCHIVE, UIMSG_CREATING, UIMSG_RENAMING,
  UIMSG_RECVOLCALCCHECKSUM, UIMSG_RECVOLFOUND, UIMSG_RECVOLMISSING,
  UIMSG_MISSINGVOL, UIMSG_RECONSTRUCTING, UIMSG_CHECKSUM, UIMSG_FAT32SIZE,
  UIMSG_SKIPENCARC, UIMSG_FILERENAME, 

  UIWAIT_FIRST,
  UIWAIT_DISKFULLNEXT, UIWAIT_FCREATEERROR, UIWAIT_BADPSW,

  UIEVENT_FIRST,
  UIEVENT_SEARCHDUPFILESSTART, UIEVENT_SEARCHDUPFILESEND,
  UIEVENT_CLEARATTRSTART, UIEVENT_CLEARATTRFILE,
  UIEVENT_DELADDEDSTART, UIEVENT_DELADDEDFILE, UIEVENT_FILESFOUND,
  UIEVENT_ERASEDISK, UIEVENT_FILESUMSTART, UIEVENT_FILESUMPROGRESS,
  UIEVENT_FILESUMEND, UIEVENT_PROTECTSTART, UIEVENT_PROTECTEND,
  UIEVENT_TESTADDEDSTART, UIEVENT_TESTADDEDEND, UIEVENT_RRTESTINGSTART,
  UIEVENT_RRTESTINGEND, UIEVENT_NEWARCHIVE, UIEVENT_NEWREVFILE
};

// Flags for uiAskReplace function.
enum UIASKREP_FLAGS {
  UIASKREP_F_NORENAME     = 0x01, // Hide "Rename" button.
  UIASKREP_F_EXCHSRCDEST  = 0x02, // Exchange source and destination file metadata.
  UIASKREP_F_SHOWNAMEONLY = 0x04, // Hide source file path.
  UIASKREP_F_SINGLEFILE   = 0x08, // Single file is processed, hide "Yes/No to All" buttons.
  UIASKREP_F_SRCFOLDER    = 0x10  // Source is a folder.
};

// Codes returned by uiAskReplace. Note that uiAskReplaceEx returns only
// UIASKREP_R_REPLACE, UIASKREP_R_SKIP and UIASKREP_R_CANCEL codes.
enum UIASKREP_RESULT {
  UIASKREP_R_REPLACE,UIASKREP_R_SKIP,UIASKREP_R_REPLACEALL,UIASKREP_R_SKIPALL,
  UIASKREP_R_RENAME,UIASKREP_R_RENAMEAUTO,UIASKREP_R_CANCEL,UIASKREP_R_UNUSED
};

UIASKREP_RESULT uiAskReplace(std::wstring &Name,int64 FileSize,RarTime *FileTime,uint Flags);
UIASKREP_RESULT uiAskReplaceEx(CommandData *Cmd,std::wstring &Name,int64 FileSize,RarTime *FileTime,uint Flags);
bool GetAutoRenamedName(std::wstring &Name);

void uiInit(SOUND_NOTIFY_MODE Sound);


void uiStartArchiveExtract(bool Extract,const std::wstring &ArcName);
bool uiStartFileExtract(const std::wstring &FileName,bool Extract,bool Test,bool Skip);
void uiExtractProgress(int64 CurFileSize,int64 TotalFileSize,int64 CurSize,int64 TotalSize);
void uiProcessProgress(const char *Command,int64 CurSize,int64 TotalSize);

enum UIPASSWORD_TYPE
{
  UIPASSWORD_GLOBAL,  // For -p, -hp without parameter or Ctrl+P in WinRAR.
  UIPASSWORD_FILE,    // Extracting an encrypted file.
  UIPASSWORD_ARCHIVE, // Extracting or opening an encrypted header archive.
};

bool uiGetPassword(UIPASSWORD_TYPE Type,const std::wstring &FileName,SecPassword *Password,CheckPassword *CheckPwd);
bool uiIsGlobalPasswordSet();

enum UIALARM_TYPE {UIALARM_ERROR, UIALARM_INFO, UIALARM_QUESTION};
void uiAlarm(UIALARM_TYPE Type);

void uiEolAfterMsg();

bool uiAskNextVolume(std::wstring &VolName);
#if !defined(SILENT) && !defined(SFX_MODULE)
void uiAskRepeatRead(const std::wstring &FileName,bool &Ignore,bool &All,bool &Retry,bool &Quit);
#endif
bool uiAskRepeatWrite(const std::wstring &FileName,bool DiskFull);

bool uiDictLimit(CommandData *Cmd,const std::wstring &FileName,uint64 DictSize,uint64 MaxDictSize);

#ifndef SFX_MODULE
const wchar *uiGetMonthName(uint Month);
const wchar *uiGetWeekDayName(uint Day);
#endif

// Wrapper for [u]int64, so template instantiation doesn't mix them with uint.
struct uiMsg64
{
  // unsigned __int64 is guaranteed to be at least 64 bit.
  // We use it here, because we print it with %llu later.
  unsigned __int64 Data;
  uiMsg64(uint64 D) {Data=(unsigned __int64)D;}
};

class uiMsgStore
{
  private:
#if defined(_MSC_VER) && (_MSC_VER < 1500) /* VC6 */
    enum { MAX_MSG = 8 };
    #else
        static const size_t MAX_MSG = 8;
    #endif /* VC6 */

    const wchar *Str[MAX_MSG];
    uint Num[MAX_MSG];
    unsigned __int64 Num64[MAX_MSG]; // Use unsigned __int64, because we print it with %llu later.
    uint StrSize,NumSize,Num64Size;
    UIMESSAGE_CODE Code;
  public:
    uiMsgStore(UIMESSAGE_CODE Code)
    {
      // Init arrays in case a caller passes fewer parameters than expected.
      for (uint I=0;I<ASIZE(Str);I++)
        Str[I]=L"";
      memset(Num,0,sizeof(Num));
      memset(Num64,0,sizeof(Num64));

      StrSize=NumSize=Num64Size=0;
      this->Code=Code;
    }
    uiMsgStore& operator << (const wchar *s)
    {
      if (StrSize<MAX_MSG)
        Str[StrSize++]=s;
      return *this;
    }
    uiMsgStore& operator << (const std::wstring &s)
    {
      if (StrSize<MAX_MSG)
        Str[StrSize++]=s.c_str();
      return *this;
    }
    uiMsgStore& operator << (uint n)
    {
      if (NumSize<MAX_MSG)
        Num[NumSize++]=n;
      return *this;
    }
    uiMsgStore& operator << (uiMsg64 D)
    {
      if (Num64Size<MAX_MSG)
        Num64[Num64Size++]=D.Data;
      return *this;
    }

    void Msg();
};


#if defined(_MSC_VER) && (_MSC_VER < 1500) /* VC6: no variadic templates / rvalue refs (VC6_UIMSG) */
inline void uiMsgBase(uiMsgStore &Store)
{
  // Called last, when no parameters are left.
}
template<class T1> void uiMsgBase(uiMsgStore &Store,const T1 &a1)
{
  Store<<a1;
}
template<class T1,class T2> void uiMsgBase(uiMsgStore &Store,const T1 &a1,const T2 &a2)
{
  Store<<a1;
  uiMsgBase(Store,a2);
}
template<class T1,class T2,class T3> void uiMsgBase(uiMsgStore &Store,const T1 &a1,const T2 &a2,const T3 &a3)
{
  Store<<a1;
  uiMsgBase(Store,a2,a3);
}
template<class T1,class T2,class T3,class T4> void uiMsgBase(uiMsgStore &Store,const T1 &a1,const T2 &a2,const T3 &a3,const T4 &a4)
{
  Store<<a1;
  uiMsgBase(Store,a2,a3,a4);
}
template<class T1,class T2,class T3,class T4,class T5> void uiMsgBase(uiMsgStore &Store,const T1 &a1,const T2 &a2,const T3 &a3,const T4 &a4,const T5 &a5)
{
  Store<<a1;
  uiMsgBase(Store,a2,a3,a4,a5);
}
inline void uiMsg(UIMESSAGE_CODE Code)
{
  uiMsgStore Store(Code);
  Store.Msg();
}
template<class T1> void uiMsg(UIMESSAGE_CODE Code,const T1 &a1)
{
  uiMsgStore Store(Code);
  uiMsgBase(Store,a1);
  Store.Msg();
}
template<class T1,class T2> void uiMsg(UIMESSAGE_CODE Code,const T1 &a1,const T2 &a2)
{
  uiMsgStore Store(Code);
  uiMsgBase(Store,a1,a2);
  Store.Msg();
}
template<class T1,class T2,class T3> void uiMsg(UIMESSAGE_CODE Code,const T1 &a1,const T2 &a2,const T3 &a3)
{
  uiMsgStore Store(Code);
  uiMsgBase(Store,a1,a2,a3);
  Store.Msg();
}
template<class T1,class T2,class T3,class T4> void uiMsg(UIMESSAGE_CODE Code,const T1 &a1,const T2 &a2,const T3 &a3,const T4 &a4)
{
  uiMsgStore Store(Code);
  uiMsgBase(Store,a1,a2,a3,a4);
  Store.Msg();
}
template<class T1,class T2,class T3,class T4,class T5> void uiMsg(UIMESSAGE_CODE Code,const T1 &a1,const T2 &a2,const T3 &a3,const T4 &a4,const T5 &a5)
{
  uiMsgStore Store(Code);
  uiMsgBase(Store,a1,a2,a3,a4,a5);
  Store.Msg();
}
#else
inline void uiMsgBase(uiMsgStore &Store)
{
  // Called last, when no parameters are left.
}

template<class T1,class... TN> void uiMsgBase(uiMsgStore &Store,T1&& a1,TN&&... aN)
{
  // Process first parameter and pass the rest to same uiMsgBase.
  Store<<a1;
  uiMsgBase(Store,aN...);
}


// Use variadic templates.
//
// We must pass variable parameters by reference, so no temporary copies are
// created for custom string objects like CStringBase in 7-Zip decompression
// code. Such temporary copies would be destroyed inside of recursive
// uiMsgBase calls, leaving us with Str[] items pointing at released memory.
// Since we pass integer values as well, we can't use & references
// and must resort to && rvalue references.
template<class... TN> void uiMsg(UIMESSAGE_CODE Code,TN&&... aN)
{
  uiMsgStore Store(Code);
  uiMsgBase(Store,aN...);
  Store.Msg();
}
#endif /* VC6_UIMSG */

#endif

/* VC6_ENUM2 */
