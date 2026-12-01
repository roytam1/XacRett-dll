/*
 * WinZip AE-3 AES-256-GCM support. SPDX-License-Identifier: MIT-0
 * This C89 implementation intentionally shares only the existing AES block
 * cipher, and leaves AE-1/AE-2 PBKDF2-SHA1/CTR/HMAC unchanged.
 * Included at the end of wzaes.c, not a separate translation unit.
 */

#ifndef NO_AES

# define Q32(x) ((x) & 0xffffffffUL)

# define QR(x, n) (((x) >> (n)) | Q32 ((x) << (32 - (n))))

/* The SHA-256 core is the shared xtrsha implementation; AE-3 keeps only
   the HMAC/KDF framing below.  The K constant and block compressor that
   used to live here were byte-identical to xtrsha's. */
#include "xtrsha.h"

typedef xtr_sha256 ae3_sha;

static void ae3_sha_init (ae3_sha *s) { xtr_sha256_init (s); }
static void ae3_sha_update (ae3_sha *s, const unsigned char *p, size_t n)
  { xtr_sha256_update (s, p, n); }
static void ae3_sha_final (ae3_sha *s, unsigned char d[32])
  { xtr_sha256_final (s, d); }
static void ae3_sha_block (ae3_sha *s, const unsigned char *p)
  { xtr_sha256_block (s, p); }

typedef struct
{
  ae3_sha a, b;
} ae3_hmac;

static void
ae3_hmac_init (ae3_hmac *h, const unsigned char *key, size_t n)
{
  unsigned char ip[64], op[64], digest[32];
  unsigned i;

  if (n > 64)
    {
      ae3_sha s;
      ae3_sha_init (&s);
      ae3_sha_update (&s, key, n);
      ae3_sha_final (&s, digest);
      key = digest;
      n = 32;
    }

  memset (ip, 0x36, sizeof (ip));
  memset (op, 0x5c, sizeof (op));

  for (i = 0; i < n; i++)
    {
      ip[i] ^= key[i];
      op[i] ^= key[i];
    }

  ae3_sha_init (&h->a);
  ae3_sha_update (&h->a, ip, 64);
  ae3_sha_init (&h->b);
  ae3_sha_update (&h->b, op, 64);
  iz_aes_wipe (ip, sizeof (ip));
  iz_aes_wipe (op, sizeof (op));
  iz_aes_wipe (digest, sizeof (digest));
}

static void
ae3_hmac_final (ae3_hmac *h, unsigned char d[32])
{
  unsigned char temp[32];

  ae3_sha_final (&h->a, temp);
  ae3_sha_update (&h->b, temp, 32);
  ae3_sha_final (&h->b, d);
  iz_aes_wipe (temp, sizeof (temp));
}

static void
ae3_hmac_run (const unsigned char *key, size_t kn, const unsigned char *a,
              size_t an, const unsigned char *b, size_t bn,
              unsigned char d[32])
{
  ae3_hmac h;

  ae3_hmac_init (&h, key, kn);
  ae3_sha_update (&h.a, a, an);

  if (bn)
    {
      ae3_sha_update (&h.a, b, bn);
    }

  ae3_hmac_final (&h, d);
}

static int
ae3_pbkdf (const char *pass, const unsigned char salt[16],
           unsigned long iterations, unsigned char d[32])
{
  unsigned char s[20], u[32], t[32];
  unsigned long round;
  unsigned i;
  ae3_hmac h, base;
  size_t n;

  if (iterations < 1 || iterations > 64000000UL || pass == NULL)
    {
      return 0;
    }

  n = strlen (pass);
  memcpy (s, salt, 16);
  s[16] = 0;
  s[17] = 0;
  s[18] = 0;
  s[19] = 1;
  ae3_hmac_init (&base, (const unsigned char *)pass, n);
  h = base;
  ae3_sha_update (&h.a, s, 20);
  ae3_hmac_final (&h, u);
  memcpy (t, u, 32);

  for (round = 1; round < iterations; round++)
    {
      h = base;
      ae3_sha_update (&h.a, u, 32);
      ae3_hmac_final (&h, u);

      for (i = 0; i < 32; i++)
        {
          t[i] ^= u[i];
        }
    }

  iz_aes_wipe (&base, sizeof (base));
  memcpy (d, t, 32);
  iz_aes_wipe (s, sizeof (s));
  iz_aes_wipe (t, sizeof (t));
  iz_aes_wipe (u, sizeof (u));

  return 1;
}

static void
ae3_expand (const unsigned char prk[32], const unsigned char *info, size_t n,
            unsigned char *dst, size_t out)
{
  unsigned char t[32], v[64];
  size_t take;
  unsigned char count = 1;
  unsigned prior = 0;

  while (out)
    {
      if (prior)
        {
          memcpy (v, t, prior);
        }

      memcpy (v + prior, info, n);
      v[prior + n] = count++;
      ae3_hmac_run (prk, 32, v, prior + n + 1, NULL, 0, t);
      take = out < 32 ? out : 32;
      memcpy (dst, t, take);
      dst += take;
      out -= take;
      prior = 32;
    }
  iz_aes_wipe (t, sizeof (t));
  iz_aes_wipe (v, sizeof (v));
}

static void
ae3_ghash_block (iz_ae3 *c, const unsigned char p[16])
{
  unsigned char v[16], z[16];
  unsigned i, j, k;
  unsigned carry;

#ifdef IZ_GHASH_PCLMUL_ENABLED
  if (iz_ghash_pclmul_available ())
    {
      iz_ghash_pclmul_block (c->acc, c->h, p);
      return;
    }
#endif
#ifdef IZ_ARM_PMULL_ENABLED
  if (iz_arm_has (IZ_ARM_PMULL_BIT))
    {
      iz_arm_ghash_block (c->acc, c->h, p);
      return;
    }
#endif

  memcpy (v, c->h, 16);
  memset (z, 0, sizeof (z));

  for (i = 0; i < 16; i++)
    {
      unsigned char x = (unsigned char)(c->acc[i] ^ p[i]);

      for (j = 0; j < 8; j++)
        {
          if (x & (0x80U >> j))
            {
              for (k = 0; k < 16; k++)
                {
                  z[k] ^= v[k];
                }
            }

          carry = v[15] & 1U;

          for (k = 15; k > 0; k--)
            {
              v[k] = (unsigned char)((v[k] >> 1) | ((v[k - 1] & 1U) << 7));
            }

          v[0] = (unsigned char)((v[0] >> 1) ^ (carry ? 0xe1U : 0));
        }
    }

  memcpy (c->acc, z, 16);
  iz_aes_wipe (v, sizeof (v));
  iz_aes_wipe (z, sizeof (z));
}

/* NIST SP 800-38D: no more than 2^39-256 ciphertext bits per key. */
static int
ae3_room (iz_ae3 *c, size_t n)
{
  unsigned long add = (unsigned long)n, hi, lo;

  if (n > (size_t)0xffffffffUL)
    {
      return 0;
    }

  lo = Q32 (c->data_lo + add);
  hi = c->data_hi + (lo < c->data_lo);

  return hi < 15UL || (hi == 15UL && lo <= 0xffffffe0UL);
}

int
iz_ae3_update (iz_ae3 *c, const unsigned char *p, size_t n)
{
  size_t take;
  unsigned long old = c->data_lo;

  if (!ae3_room (c, n))
    {
      return 0;
    }

  c->data_lo = Q32 (c->data_lo + (unsigned long)n);
  c->data_hi = Q32 (c->data_hi + (c->data_lo < old));

  while (n)
    {
      take = 16U - c->partial_n;
      if (take > n)
        {
          take = n;
        }

      memcpy (c->partial + c->partial_n, p, take);
      c->partial_n += (unsigned)take;
      p += take;
      n -= take;

      if (c->partial_n == 16)
        {
          ae3_ghash_block (c, c->partial);
          c->partial_n = 0;
        }
    }

  return 1;
}

static void
ae3_next (iz_ae3 *c)
{
  int k;

  for (k = 15; k >= 12; k--)
    {
      if (++c->ctr[k] != 0)
        {
          break;
        }
    }

  aes_encrypt_block (&c->aes, c->ctr, c->stream);
  c->stream_n = 0;
}

int
iz_ae3_encrypt (iz_ae3 *c, unsigned char *p, size_t n)
{
  size_t i;

  if (!ae3_room (c, n))
    {
      return 0;
    }

  for (i = 0; i < n; i++)
    {
      if (c->stream_n == 16)
        {
          ae3_next (c);
        }

      p[i] ^= c->stream[c->stream_n++];
    }

  return iz_ae3_update (c, p, n);
}

void
iz_ae3_decrypt (iz_ae3 *c, unsigned char *p, size_t n)
{
  size_t i;

  iz_ae3_update (c, p, n);

  for (i = 0; i < n; i++)
    {
      if (c->stream_n == 16)
        {
          ae3_next (c);
        }

      p[i] ^= c->stream[c->stream_n++];
    }
}

void
iz_ae3_final (iz_ae3 *c, unsigned char tag[16], unsigned char fin[4])
{
  unsigned char len[16], raw[32];
  unsigned i;

  if (c->partial_n)
    {
      memset (c->partial + c->partial_n, 0, 16 - c->partial_n);
      ae3_ghash_block (c, c->partial);
      c->partial_n = 0;
    }

  memset (len, 0, sizeof (len));

  /* 64-bit ciphertext length in bits; AAD length is zero. */
  for (i = 0; i < 4; i++)
    {
      len[8 + i]
          = (unsigned char)((Q32 ((c->data_hi << 3) | (c->data_lo >> 29)))
                            >> (24 - 8 * i));
      len[12 + i] = (unsigned char)(Q32 (c->data_lo << 3) >> (24 - 8 * i));
    }

  ae3_ghash_block (c, len);
  aes_encrypt_block (&c->aes, c->j0, len);

  for (i = 0; i < 16; i++)
    {
      tag[i] = (unsigned char)(len[i] ^ c->acc[i]);
    }

  ae3_hmac_run (c->aut, 32, (const unsigned char *)"FIN\0", 4, tag, 16, raw);
  memcpy (fin, raw, 4);
  iz_aes_wipe (raw, sizeof (raw));
  iz_aes_wipe (len, sizeof (len));
}

int
iz_ae3_init (iz_ae3 *c, const char *password, const unsigned char salt[16],
             const unsigned char ctr[4], unsigned long iter,
             unsigned char kcv[4])
{
  unsigned char prk[32], dek[32], nonce[12], info[8], raw[32], zero[16];

  if (!ae3_pbkdf (password, salt, iter, prk))
    {
      return 0;
    }

  memset (c, 0, sizeof (*c));
  ae3_expand (prk, (const unsigned char *)"AUT\0", 4, c->aut, 32);
  ae3_hmac_run (c->aut, 32, (const unsigned char *)"KCV\0", 4, NULL, 0, raw);
  memcpy (kcv, raw, 4);
  memcpy (info, "DEK\0", 4);
  memcpy (info + 4, ctr, 4);
  ae3_expand (prk, info, 8, dek, 32);
  memcpy (info, "NCE\0", 4);
  ae3_expand (prk, info, 8, nonce, 12);
  aes_expand (c->aes.expanded, &c->aes.rounds, dek, 8);
  memcpy (c->j0, nonce, 12);
  c->j0[15] = 1;
  memcpy (c->ctr, c->j0, 16);
  c->stream_n = 16;
  memset (zero, 0, sizeof (zero));
  aes_encrypt_block (&c->aes, zero, c->h);
  iz_aes_wipe (prk, sizeof (prk));
  iz_aes_wipe (dek, sizeof (dek));
  iz_aes_wipe (nonce, sizeof (nonce));
  iz_aes_wipe (info, sizeof (info));
  iz_aes_wipe (raw, sizeof (raw));
  iz_aes_wipe (zero, sizeof (zero));

  return 1;
}

void
iz_ae3_salt_counter (const unsigned char salt[16], unsigned char ctr[4])
{
  ae3_sha s;
  unsigned char d[32];

  ae3_sha_init (&s);
  ae3_sha_update (&s, salt, 16);
  ae3_sha_final (&s, d);
  memcpy (ctr, d, 4);
  iz_aes_wipe (d, sizeof (d));
}

int
iz_ae3_equal (const unsigned char *a, const unsigned char *b, size_t n)
{
  unsigned char diff = 0;
  size_t i;

  for (i = 0; i < n; i++)
    {
      diff |= (unsigned char)(a[i] ^ b[i]);
    }

  return diff == 0;
}

#endif /* ifndef NO_AES */
