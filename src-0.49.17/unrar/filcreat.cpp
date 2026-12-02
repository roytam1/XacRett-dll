#include "rar.hpp"

// If NewFile==NULL, we delete existing file or folder after user confirmation
// without creating a new folder. It is useful when user needs to confirm
// overwriting an existing file or folder to create a folder or link.
bool FileCreate(CommandData *Cmd,File *NewFile,std::wstring &Name,
                bool *UserReject,int64 FileSize,RarTime *FileTime,
                FILECR_FLAGS Flags)
{
  bool WriteOnly=(Flags & FILECR_WRITEONLY)!=0;
  if (UserReject!=NULL)
    *UserReject=false;
#ifdef _WIN_ALL
  bool ShortNameChanged=false;
#endif
  while (FileExist(Name))
  {
#if defined(_WIN_ALL)
    if (!ShortNameChanged)
    {
      // Avoid the infinite loop if UpdateExistingShortName returns
      // the same name.
      ShortNameChanged=true;

      // Maybe our long name matches the short name of existing file.
      // Let's check if we can change the short name.
      if (UpdateExistingShortName(Name))
        continue;
    }
    // Allow short name check again. It is necessary, because rename and
    // autorename below can change the name, so we need to check it again.
    ShortNameChanged=false;
#endif

    // Hide "Rename" button if source file isn't defined.
    uint AskRepFlags=(NewFile==nullptr ? UIASKREP_F_NORENAME:0);
    if ((Flags & FILECR_FOLDER)!=0)
      AskRepFlags|=UIASKREP_F_SRCFOLDER; // Source is folder.
    UIASKREP_RESULT Choice=uiAskReplaceEx(Cmd,Name,FileSize,FileTime,(UIASKREP_FLAGS)AskRepFlags);

    if (Choice==UIASKREP_R_REPLACE)
      break;
    if (Choice==UIASKREP_R_SKIP)
    {
      if (UserReject!=NULL)
        *UserReject=true;
      return false;
    }
    if (Choice==UIASKREP_R_CANCEL)
      ErrHandler.Exit(RARX_USERBREAK);
  }

  // Try to truncate the existing file first instead of delete,
  // so we preserve existing file permissions, such as NTFS permissions,
  // also as "Compressed" attribute and hard links. In GUI version we avoid
  // deleting an existing file for non-.rar archive formats as well.
  uint FileMode=WriteOnly ? FMF_WRITE|FMF_SHAREREAD:FMF_UPDATE|FMF_SHAREREAD;
  if (NewFile!=NULL && NewFile->Create(Name,FileMode))
    return true;

  CreatePath(Name,true,Cmd->DisableNames);
  return NewFile!=NULL ? NewFile->Create(Name,FileMode):DelFile(Name);
}


#if defined(_WIN_ALL)
// If we find a file, which short name is equal to 'Name', we try to change
// its short name, while preserving the long name. It helps when unpacking
// an archived file, which long name is equal to short name of already
// existing file. Otherwise we would overwrite the already existing file,
// even though its long name does not match the name of unpacking file.
bool UpdateExistingShortName(const std::wstring &Name)
{
  /* VC6/retro: GetLongPathNameW is 98+, load dynamically (VC6_GLPN). */
  typedef DWORD (WINAPI *GLPNFUNC)(LPCWSTR,LPWSTR,DWORD);
  HMODULE hKrnl=GetModuleHandle(L"kernel32.dll");
  GLPNFUNC pGlpn=hKrnl==NULL ? NULL : (GLPNFUNC)GetProcAddress(hKrnl,"GetLongPathNameW");
  if (pGlpn==NULL)
    return false;
  /* GetShortPathNameW is 2000+ and, like GetLongPathNameW above, must
     not be a static import (VC6_GSPN).  Without it this function has
     nothing to do: it only exists to preserve the long name of an
     existing file whose short name matches, so skipping it is safe. */
  typedef DWORD (WINAPI *GSPNFUNC)(LPCWSTR,LPWSTR,DWORD);
  GSPNFUNC pGspn=hKrnl==NULL ? NULL : (GSPNFUNC)GetProcAddress(hKrnl,"GetShortPathNameW");
  if (pGspn==NULL)
    return false;
  DWORD Res=pGlpn(Name.c_str(),NULL,0);
  if (Res==0)
    return false;
  std::vector<wchar> LongPathBuf(Res);
  Res=pGlpn(Name.c_str(),&LongPathBuf[0],(DWORD)LongPathBuf.size());
  if (Res==0 || Res>=LongPathBuf.size())
    return false;
  Res=pGspn(Name.c_str(),NULL,0);
  if (Res==0)
    return false;
  std::vector<wchar> ShortPathBuf(Res);
  Res=pGspn(Name.c_str(),&ShortPathBuf[0],(DWORD)ShortPathBuf.size());
  if (Res==0 || Res>=ShortPathBuf.size())
    return false;
  std::wstring LongPathName=&LongPathBuf[0];
  std::wstring ShortPathName=&ShortPathBuf[0];
  
  std::wstring LongName=PointToName(LongPathName);
  std::wstring ShortName=PointToName(ShortPathName);

  // We continue only if file has a short name, which does not match its
  // long name, and this short name is equal to name of file which we need
  // to create.
  if (ShortName.empty() || wcsicomp(LongName,ShortName)==0 ||
      wcsicomp(PointToName(Name),ShortName)!=0)
    return false;

  // Generate the temporary new name for existing file.
  std::wstring NewName;
  for (uint I=0;I<10000 && NewName.empty();I+=123)
  {
    // Here we copy the path part of file to create. We'll make the temporary
    // file in the same folder.
    NewName=Name;

    // Here we set the random name part.
    { wchar NumBuf[32]; swprintf(NumBuf,L"%u",(uint)I); SetName(NewName,std::wstring(L"rtmp")+NumBuf); }
    
    // If such file is already exist, try next random name.
    if (FileExist(NewName))
      NewName.erase(NewName.begin(),NewName.end());
  }

  // If we could not generate the name not used by any other file, we return.
  if (NewName.empty())
    return false;
  
  // FastFind returns the name without path, but we need the fully qualified
  // name for renaming, so we use the path from file to create and long name
  // from existing file.
  std::wstring FullName=Name;
  SetName(FullName,LongName);
  
  // Rename the existing file to randomly generated name. Normally it changes
  // the short name too.
  if (!MoveFile(FullName.c_str(),NewName.c_str()))
    return false;

  // Now we need to create the temporary empty file with same name as
  // short name of our already existing file. We do it to occupy its previous
  // short name and not allow to use it again when renaming the file back to
  // its original long name.
  File KeepShortFile;
  bool Created=false;
  if (!FileExist(Name))
    Created=KeepShortFile.Create(Name,FMF_WRITE|FMF_SHAREREAD);

  // Now we rename the existing file from temporary name to original long name.
  // Since its previous short name is occupied by another file, it should
  // get another short name.
  MoveFile(NewName.c_str(),FullName.c_str());

  if (Created)
  {
    // Delete the temporary zero length file occupying the short name,
    KeepShortFile.Close();
    KeepShortFile.Delete();
  }
  // We successfully changed the short name. We do not use the simpler
  // SetFileShortName Windows API call, because it requires SE_RESTORE_NAME
  // privilege.
  return true;
}
#endif
