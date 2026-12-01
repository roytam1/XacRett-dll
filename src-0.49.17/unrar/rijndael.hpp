#ifndef _RIJNDAEL_H_
#define _RIJNDAEL_H_
/**************************************************************************
 * RAR3/RAR5 AES-CBC.  The cipher itself is the shared wzaes block core;
 * this class keeps only the RAR-side CBC state and IV handling, so the
 * crypt3.cpp/crypt5.cpp call sites do not change.  Both implementations
 * were public domain (Szymon Stefanek's Rijndael and the wzaes core).
 **************************************************************************/

extern "C" {
#include "../wzaes/wzaes.h"
}

#define MAX_IV_SIZE 16

class Rijndael
{
  private:
    // RAR always uses CBC, but SetCBCMode is kept for API compatibility.
    bool     CBCMode;
    byte     m_initVector[MAX_IV_SIZE];
    iz_aesblk m_blk;

  public:
    Rijndael();
    ~Rijndael();
    void Init(bool Encrypt,const byte *key,uint keyLen,const byte *initVector);
    void blockEncrypt(const byte *input, size_t inputLen, byte *outBuffer);
    void blockDecrypt(const byte *input, size_t inputLen, byte *outBuffer);
    void SetCBCMode(bool Mode) {CBCMode=Mode;}
};

#endif // _RIJNDAEL_H_
