#include "rar.hpp"

/* RAR5 uses SHA-1/SHA-256 based KDFs and password checks.  The
   compressor is the shared MIT-0 xtrsha core; this keeps the UnRAR
   sha256_context API used by crypt5.cpp and arcread.cpp unchanged. */
void sha256_init(sha256_context *ctx)
{
  xtr_sha256_init(&ctx->x);
}


void sha256_process(sha256_context *ctx, const void *Data, size_t Size)
{
  xtr_sha256_update(&ctx->x, (const byte *)Data, Size);
}


void sha256_done(sha256_context *ctx, byte *Digest)
{
  xtr_sha256_final(&ctx->x, Digest);
}


void sha256_get(const void *Data, size_t Size, byte *Digest)
{
  sha256_context ctx;
  sha256_init(&ctx);
  sha256_process(&ctx, Data, Size);
  sha256_done(&ctx, Digest);
}
