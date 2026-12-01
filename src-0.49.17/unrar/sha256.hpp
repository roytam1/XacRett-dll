#ifndef _RAR_SHA256_
#define _RAR_SHA256_

#define SHA256_DIGEST_SIZE 32

#include "../wzaes/xtrsha.h"

typedef struct
{
  xtr_sha256 x;
} sha256_context;

void sha256_init(sha256_context *ctx);
void sha256_process(sha256_context *ctx, const void *Data, size_t Size);
void sha256_done(sha256_context *ctx, byte *Digest);
void sha256_get(const void *Data, size_t Size, byte *Digest);

#endif
