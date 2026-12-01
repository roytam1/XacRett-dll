/* Sha256.c -- SHA-256 wrapper over the shared wzaes xtrsha core.
   Public domain (7-Zip SDK API); the compressor is MIT-0 xtrsha.c. */
#include "Sha256.h"
#include <string.h>

void Sha256Prepare(void) { }

BoolInt Sha256_SetFunction(CSha256 *p, unsigned algo)
{
  (void)p;
  return (algo == SHA256_ALGO_DEFAULT || algo == SHA256_ALGO_SW) ? 1 : 0;
}

void Sha256_InitState(CSha256 *p) { memset(p, 0, sizeof(*p)); }

void Sha256_Init(CSha256 *p) { xtr_sha256_init(&p->x); }

void Sha256_Update(CSha256 *p, const Byte *data, size_t size)
{
  xtr_sha256_update(&p->x, data, size);
}

void Sha256_Final(CSha256 *p, Byte *digest)
{
  xtr_sha256_final(&p->x, digest);
}
