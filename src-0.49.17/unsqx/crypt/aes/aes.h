/*
 -------------------------------------------------------------------------
 Copyright (c) 2001, Dr Brian Gladman <brg@gladman.me.uk>, Worcester, UK.
 All rights reserved.

 LICENSE TERMS

 The free distribution and use of this software in both source and binary 
 form is allowed (with or without changes) provided that:

   1. distributions of this source code include the above copyright 
      notice, this list of conditions and the following disclaimer;

   2. distributions in binary form include the above copyright
      notice, this list of conditions and the following disclaimer
      in the documentation and/or other associated materials;

   3. the copyright holder's name is not used to endorse products 
      built using this software without specific written permission. 

 DISCLAIMER

 This software is provided 'as is' with no explcit or implied warranties
 in respect of any properties, including, but not limited to, correctness 
 and fitness for purpose.
 -------------------------------------------------------------------------
 Issue Date: 21/01/2002

 This file contains the definitions required to use AES (Rijndael) in C.
*/

#ifndef _AES_H
#define _AES_H

/* SQX only needs AES-128 block decryption of a key derived from MD5.
   The cipher itself now lives in wzaes (public domain) and is shared with
   ZIP/EGG, 7zAES and RAR; these names are kept so sqx_dec.c/arcio.c and
   ArcStruct do not need to change. */
#include "uitypes.h"
#include "../../../wzaes/wzaes.h"

#if defined(__cplusplus)
extern "C"
{
#endif

typedef uint16_t aes_fret;
#define aes_bad 0
#define aes_good 1
#define aes_rval aes_fret

typedef iz_aesblk aes_ctx;

aes_rval aes_dec_key(const unsigned char in_key[], unsigned int klen, aes_ctx cx[1]);
aes_rval aes_dec_blk(const unsigned char in_blk[], unsigned char out_blk[], const aes_ctx cx[1]);

#if defined(__cplusplus)
}
#endif

#endif
