/**************************************************************************
 * RAR3/RAR5 AES-CBC adapter over the shared wzaes block cipher.
 *
 * The original Szymon Stefanek Rijndael tables, SSE/NEON paths and key
 * expansion are gone; iz_aesblk in wzaes.c supplies both directions for
 * AES-128/192/256.  What remains here is the CBC chaining and the IV
 * carry-over between calls, which the RAR decryption code relies on.
 **************************************************************************/
#include "rar.hpp"

Rijndael::Rijndael()
{
  CBCMode=true;
  memset(m_initVector,0,sizeof(m_initVector));
  memset(&m_blk,0,sizeof(m_blk));
}


Rijndael::~Rijndael()
{
  cleandata(m_initVector,sizeof(m_initVector));
  cleandata(&m_blk,sizeof(m_blk));
}


void Rijndael::Init(bool Encrypt,const byte *key,uint keyLen,const byte *initVector)
{
  // Both schedules are derived from the key; the unused direction is
  // harmless.  keyLen is in bits, as in the original RAR code.
  (void)Encrypt; // Encrypt and decrypt keys come from the same expansion.
  iz_aesblk_init(&m_blk,key,keyLen/8U);
  if (initVector==NULL)
    memset(m_initVector,0,sizeof(m_initVector));
  else
    memcpy(m_initVector,initVector,MAX_IV_SIZE);
}


void Rijndael::blockDecrypt(const byte *input,size_t inputLen,byte *outBuffer)
{
  if (inputLen==0)
    return;
  size_t numBlocks=inputLen/16;
  byte prev[16],cur[16],out[16];
  memcpy(prev,m_initVector,16);
  for (size_t I=0;I<numBlocks;I++)
  {
    memcpy(cur,input+16*I,16);
    iz_aesblk_decrypt(&m_blk,cur,out);
    if (CBCMode)
      for (uint J=0;J<16;J++)
        out[J]=(byte)(out[J]^prev[J]);
    memcpy(prev,cur,16);
    memcpy(outBuffer+16*I,out,16);
  }
  memcpy(m_initVector,prev,16);
  cleandata(prev,sizeof(prev));
  cleandata(cur,sizeof(cur));
  cleandata(out,sizeof(out));
}


void Rijndael::blockEncrypt(const byte *input,size_t inputLen,byte *outBuffer)
{
  if (inputLen==0)
    return;
  size_t numBlocks=inputLen/16;
  byte prev[16],cur[16],out[16];
  memcpy(prev,m_initVector,16);
  for (size_t I=0;I<numBlocks;I++)
  {
    if (CBCMode)
      for (uint J=0;J<16;J++)
        cur[J]=(byte)(input[16*I+J]^prev[J]);
    else
      memcpy(cur,input+16*I,16);
    iz_aesblk_encrypt(&m_blk,cur,out);
    memcpy(prev,out,16);
    memcpy(outBuffer+16*I,out,16);
  }
  memcpy(m_initVector,prev,16);
  cleandata(prev,sizeof(prev));
  cleandata(cur,sizeof(cur));
  cleandata(out,sizeof(out));
}
