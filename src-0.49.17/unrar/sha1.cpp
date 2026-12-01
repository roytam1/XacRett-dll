#include "rar.hpp"

extern "C" {
#include "../wzaes/izsha1.h"
}

/* The standard SHA-1 transform lives in wzaes/izsha1.c (shared with
   WinZip AES, EGG and the GCA key-file path).  What remains here is the
   RAR3-specific message mutation in sha1_process_rar29 below: unrar
   writes the 16 last expanded words back into the input buffer, which
   is not part of standard SHA-1 and cannot be replaced.  */
void SHA1Transform(uint32 state[5], uint32 workspace[16], const byte buffer[64], bool inplace)
{
  iz_sha1 s;
  unsigned long w16[16];
  unsigned i;
  (void)inplace; // The shared core reads the block bytes directly.
  for (i = 0; i < 5; i++)
    s.h[i] = state[i];
  iz_sha1_block_with_w(&s, buffer, workspace ? w16 : NULL);
  for (i = 0; i < 5; i++)
    state[i] = (uint32)s.h[i];
  if (workspace != NULL)
    for (i = 0; i < 16; i++)
      workspace[i] = (uint32)w16[i];
}


/* Initialize new context */
void sha1_init(sha1_context* context)
{
  context->count = 0;
  /* SHA1 initialization constants */
  context->state[0] = 0x67452301;
  context->state[1] = 0xEFCDAB89;
  context->state[2] = 0x98BADCFE;
  context->state[3] = 0x10325476;
  context->state[4] = 0xC3D2E1F0;
}


/* Run your data through this. */
void sha1_process( sha1_context * context, const unsigned char * data, size_t len)
{
  size_t i, j = (size_t)(context->count & 63);
  context->count += len;

  if ((j + len) > 63)
  {
    memcpy(context->buffer+j, data, (i = 64-j));
    uint32 workspace[16];
    SHA1Transform(context->state, workspace, context->buffer, true);
    for ( ; i + 63 < len; i += 64)
      SHA1Transform(context->state, workspace, data+i, false);
    j = 0;
  }
  else
    i = 0;
  if (len > i)
    memcpy(context->buffer+j, data+i, len - i);
}


void sha1_process_rar29(sha1_context *context, const unsigned char *data, size_t len)
{
  size_t i, j = (size_t)(context->count & 63);
  context->count += len;

  if ((j + len) > 63)
  {
    memcpy(context->buffer+j, data, (i = 64-j));
    uint32 workspace[16];
    SHA1Transform(context->state, workspace, context->buffer, true);
    for ( ; i + 63 < len; i += 64)
    {
      SHA1Transform(context->state, workspace, data+i, false);
      for (uint k = 0; k < 16; k++)
        RawPut4(workspace[k],(void*)(data+i+k*4));
    }
    j = 0;
  }
  else
    i = 0;
  if (len > i)
    memcpy(context->buffer+j, data+i, len - i);
}


/* Add padding and return the message digest. */
void sha1_done( sha1_context* context, uint32 digest[5])
{
  uint32 workspace[16];
  uint64 BitLength = context->count * 8;
  uint BufPos = (uint)context->count & 0x3f;
  context->buffer[BufPos++] = 0x80; // Padding the message with "1" bit.

  if (BufPos!=56) // We need 56 bytes block followed by 8 byte length.
  {
    if (BufPos>56)
    {
      while (BufPos<64)
        context->buffer[BufPos++] = 0;
      BufPos=0;
    }
    if (BufPos==0)
      SHA1Transform(context->state, workspace, context->buffer, true);
    memset(context->buffer+BufPos,0,56-BufPos);
  }

  RawPutBE4((uint32)(BitLength>>32), context->buffer + 56);
  RawPutBE4((uint32)(BitLength), context->buffer + 60);

  SHA1Transform(context->state, workspace, context->buffer, true);

  for (uint i = 0; i < 5; i++)
    digest[i] = context->state[i];

  /* Wipe variables */
  sha1_init(context);
}


