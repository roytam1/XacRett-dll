/*
 * zacpack.c - standalone C89 creator/oracle for Zaurus ArChiver .ZAC archives.
 *
 * Format (reverse engineered from the Zaurus ArChiver SH-3 binary and the
 * wild fixture fixtures/zac/WNX4110.ZAC):
 *
 *   archive header:
 *       4 bytes: FF 00 26 01 (version 1) or FF 00 26 02 (version 2)
 *
 *   each member:
 *       36-byte entry header:
 *           byte 0:      0xD1
 *           bytes 1..31: member name, NUL padded (up to 31 bytes)
 *           bytes 32..35: u32le original/data length
 *       data bytes
 *       for version 2 only:
 *           u16le checksum = sum of the 36 header bytes plus all data
 *                            bytes, modulo 65536
 *
 *   end of archive:
 *       one byte 0xED
 *
 * Version 2 is what Zaurus ArChiver writes (the wild fixture is a v2
 * archive).  Version 1 is accepted by XacRett's provider and is supported
 * here with -1 so both paths can be tested.
 *
 * Usage:
 *   zacpack [-1|-2] [-p] [-o output] input [input...]
 *
 *   -1, --v1        write version 1 (default: version 2)
 *   -2, --v2        write version 2 (default)
 *   -p, --preserve  keep the input path as the member name (default:
 *                   basename only); member names are 1..31 bytes
 *   -o, --output    output archive (default: first input + ".zac")
 *   -h, --help      show this help
 *
 * With the seven members of fixtures/zac/WNX4110.ZAC extracted in their
 * original order, zacpack -2 -p reconstructs that archive byte-for-byte.
 *
 * Build with any C89 compiler, for example:
 *     cl /TC /Za /W3 /O2 zacpack.c
 *     cc -std=c89 -pedantic -O2 -o zacpack zacpack.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ZAC_MAX_NAME 31
#define ZAC_CHUNK    65536

static void write_le16(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
}

static void write_le32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
    p[2] = (unsigned char)((v >> 16) & 0xFFu);
    p[3] = (unsigned char)((v >> 24) & 0xFFu);
}

static const char *zac_basename(const char *path)
{
    const char *base = path;
    const char *p;
    for (p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }
    return base;
}

static void zac_usage(FILE *f, const char *prog)
{
    fprintf(f,
        "usage: %s [-1|-2] [-p] [-o output] input [input...]\n"
        "\n"
        "  -1, --v1        write a version 1 ZAC archive (no checksums)\n"
        "  -2, --v2        write a version 2 ZAC archive (default)\n"
        "  -p, --preserve  store input paths as member names\n"
        "                  (default: basename only; names are 1..31 bytes)\n"
        "  -o, --output    output archive (default: first input + .zac)\n"
        "  -h, --help      show this help\n",
        prog);
}

static int zac_write_member(FILE *out, const char *path, const char *name,
                            int version)
{
    FILE *in;
    unsigned char hdr[36];
    unsigned char buf[ZAC_CHUNK];
    unsigned long size;
    unsigned long total;
    unsigned long sum;
    unsigned long i;
    size_t nlen;
    size_t n;
    long fsize;

    nlen = strlen(name);
    if (nlen == 0 || nlen > ZAC_MAX_NAME) {
        fprintf(stderr, "zacpack: invalid member name length (%lu): %s\n",
                (unsigned long)nlen, name);
        return 0;
    }
    for (i = 0; i < (unsigned long)nlen; i++) {
        if (name[i] == '\0') {
            fprintf(stderr, "zacpack: NUL in member name\n");
            return 0;
        }
    }

    in = fopen(path, "rb");
    if (!in) {
        fprintf(stderr, "zacpack: cannot open input: %s\n", path);
        return 0;
    }
    if (fseek(in, 0, SEEK_END) != 0) {
        fprintf(stderr, "zacpack: cannot seek input: %s\n", path);
        fclose(in);
        return 0;
    }
    fsize = ftell(in);
    if (fsize < 0 || (unsigned long)fsize > 0xFFFFFFFFUL) {
        fprintf(stderr, "zacpack: input too large: %s\n", path);
        fclose(in);
        return 0;
    }
    if (fseek(in, 0, SEEK_SET) != 0) {
        fprintf(stderr, "zacpack: cannot rewind input: %s\n", path);
        fclose(in);
        return 0;
    }
    size = (unsigned long)fsize;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 0xD1;
    memcpy(hdr + 1, name, nlen);
    write_le32(hdr + 32, size);
    if (fwrite(hdr, 1, sizeof(hdr), out) != sizeof(hdr)) {
        fprintf(stderr, "zacpack: write error\n");
        fclose(in);
        return 0;
    }

    sum = 0;
    for (i = 0; i < (unsigned long)sizeof(hdr); i++) {
        sum = (sum + (unsigned long)hdr[i]) & 0xFFFFu;
    }
    total = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (total + (unsigned long)n > size) {
            fprintf(stderr, "zacpack: input grew while reading: %s\n", path);
            fclose(in);
            return 0;
        }
        for (i = 0; i < (unsigned long)n; i++) {
            sum = (sum + (unsigned long)buf[i]) & 0xFFFFu;
        }
        if (fwrite(buf, 1, n, out) != n) {
            fprintf(stderr, "zacpack: write error\n");
            fclose(in);
            return 0;
        }
        total += (unsigned long)n;
    }
    if (ferror(in) || total != size) {
        fprintf(stderr, "zacpack: read error: %s\n", path);
        fclose(in);
        return 0;
    }
    fclose(in);

    if (version == 2) {
        unsigned char chk[2];
        write_le16(chk, sum);
        if (fwrite(chk, 1, sizeof(chk), out) != sizeof(chk)) {
            fprintf(stderr, "zacpack: write error\n");
            return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    int version = 2;
    int preserve = 0;
    int first_input = 1;
    int i;
    int ninputs = 0;
    int ok = 1;
    const char *out_path = NULL;
    char *default_out = NULL;
    char **inputs = NULL;
    FILE *out = NULL;
    unsigned char archive_header[4];
    unsigned char end_marker = 0xED;

    inputs = (char **)malloc(sizeof(*inputs) * (size_t)(argc > 1 ? argc : 1));
    if (!inputs) {
        fprintf(stderr, "zacpack: out of memory\n");
        return 1;
    }

    for (i = 1; i < argc; i++) {
        char *arg = argv[i];
        if (first_input && arg[0] == '-' && arg[1] != '\0') {
            if (strcmp(arg, "--") == 0) {
                first_input = 0;
            } else if (strcmp(arg, "-1") == 0 || strcmp(arg, "--v1") == 0) {
                version = 1;
            } else if (strcmp(arg, "-2") == 0 || strcmp(arg, "--v2") == 0) {
                version = 2;
            } else if (strcmp(arg, "-p") == 0
                       || strcmp(arg, "--preserve") == 0) {
                preserve = 1;
            } else if (strcmp(arg, "-o") == 0
                       || strcmp(arg, "--output") == 0) {
                if (i + 1 >= argc) {
                    zac_usage(stderr, argv[0]);
                    free(inputs);
                    return 2;
                }
                out_path = argv[++i];
            } else if (strcmp(arg, "-h") == 0
                       || strcmp(arg, "--help") == 0) {
                zac_usage(stdout, argv[0]);
                free(inputs);
                return 0;
            } else {
                fprintf(stderr, "zacpack: unknown option: %s\n", arg);
                zac_usage(stderr, argv[0]);
                free(inputs);
                return 2;
            }
        } else {
            first_input = 0;
            inputs[ninputs++] = arg;
        }
    }

    if (ninputs == 0) {
        zac_usage(stderr, argv[0]);
        free(inputs);
        return 2;
    }

    if (!out_path) {
        size_t len = strlen(inputs[0]);
        default_out = (char *)malloc(len + 5);
        if (!default_out) {
            fprintf(stderr, "zacpack: out of memory\n");
            free(inputs);
            return 1;
        }
        memcpy(default_out, inputs[0], len);
        memcpy(default_out + len, ".zac", 5);
        out_path = default_out;
    }

    out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "zacpack: cannot create output: %s\n", out_path);
        free(default_out);
        free(inputs);
        return 1;
    }

    archive_header[0] = 0xFF;
    archive_header[1] = 0x00;
    archive_header[2] = 0x26;
    archive_header[3] = (unsigned char)version;
    if (fwrite(archive_header, 1, sizeof(archive_header), out)
        != sizeof(archive_header)) {
        ok = 0;
    }

    for (i = 0; ok && i < ninputs; i++) {
        const char *name = preserve ? inputs[i] : zac_basename(inputs[i]);
        if (!zac_write_member(out, inputs[i], name, version)) {
            ok = 0;
        }
    }

    if (ok && fwrite(&end_marker, 1, 1, out) != 1) {
        fprintf(stderr, "zacpack: write error\n");
        ok = 0;
    }
    if (fclose(out) != 0) {
        fprintf(stderr, "zacpack: close error\n");
        ok = 0;
    }
    if (!ok) {
        remove(out_path);
    }

    free(default_out);
    free(inputs);
    return ok ? 0 : 1;
}
