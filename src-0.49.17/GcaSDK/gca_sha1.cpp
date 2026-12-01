///////////////////////////////////////////////////////////////////
// gca_sha1.cpp -- SHA-1 (FIPS 180-1) used by the GCA "key file" mode.
//
// gcac.exe's -k<keyfile> switch hashes the key file with SHA-1 and
// uses the lower-case hex digest as the archive password.
//
//   gcac.exe.c:17433  main(): -k branch -> sub_412AF0 (init)
//   gcac.exe.c:17454  sub_412B70 (update)
//   gcac.exe.c:17456  sub_412C00 (final)
//   gcac.exe.c:17457  sub_412CB0 (digest -> 40 char lower case hex)
//
// The digest text is what ends up in the archive's key stream, so the
// hex encoding must be lower case and zero padded ("%08x" per word).
//
// The cipher itself is the shared wzaes SHA-1 core; this file keeps the
// GCA-facing one-shot/hex API so gca_api.cpp does not change.
///////////////////////////////////////////////////////////////////
#include "gca_sha1.h"
#include "../wzaes/izsha1.h"

void gcaSha1(const unsigned char* data, unsigned long len,
             unsigned char digest[20])
{
    iz_sha1_oneshot(data, (size_t)len, digest);
}

void gcaSha1Hex(const unsigned char* data, unsigned long len, char* out)
{
    static const char hex[] = "0123456789abcdef";
    unsigned char digest[20];
    int i;
    gcaSha1(data, len, digest);
    for (i = 0; i < 20; i++) {
        out[i * 2]     = hex[(digest[i] >> 4) & 0xF];
        out[i * 2 + 1] = hex[digest[i] & 0xF];
    }
    out[40] = '\0';
}
