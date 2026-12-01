/*
 * SHA-1 implementation
 * SPDX-License-Identifier: MIT-0
 * Copyright (c) 2026 Jeffrey H. Johnson <johnsonjh.dev@gmail.com>
 */

#ifndef IZ_SHA1_H
# define IZ_SHA1_H
# include <stddef.h>
# include <string.h>
# ifndef IZ_SHA1_TYPE_DEFINED

typedef struct
{
  unsigned long h[5], low, high;
  unsigned char block[64];
  unsigned used;
} iz_sha1;

#  define IZ_SHA1_TYPE_DEFINED 1
# endif /* ifndef IZ_SHA1_TYPE_DEFINED */

#ifdef __cplusplus
extern "C" {
#endif

void iz_sha1_init (iz_sha1 *s);
void iz_sha1_update (iz_sha1 *s, const unsigned char *p, size_t n);
void iz_sha1_finish (iz_sha1 *s, unsigned char out[20]);
int iz_sha1_hardware_active (void);
/* One block, optionally returning the last 16 expanded words (W[64..79]).
   RAR3's SHA-1 KDF needs those words written back into the message (see
   unrar/sha1.cpp:sha1_process_rar29); the portable path is forced when
   w16 is requested because the accelerated paths do not materialise w[]. */
void iz_sha1_block_with_w (iz_sha1 *s, const unsigned char blk[64],
                           unsigned long w16[16]);
/* Convenience one-shot, used by the GCA key-file path. */
void iz_sha1_oneshot (const unsigned char *p, size_t n,
                      unsigned char out[20]);

#ifdef __cplusplus
}
#endif

#endif /* IZ_SHA1_H */
