/*
 * askpack.c - standalone C89 packer for the Neo_ASK .ask / .apk formats.
 *
 * The container and codec are taken from XacRett's AskTool.cpp and
 * OpenArchive/OpenAsk.cpp:
 *
 *   .ask (single file):
 *       u32le original_size
 *       3 raw bytes (the first three bytes of the original file)
 *       zero or more LZSS groups, each:
 *           one flag byte (bit 0 = first item, LSB first)
 *           8 items in bit order:
 *               bit 0: one literal byte
 *               bit 1: two bytes of a back-reference
 *                      byte 0: (distance - 1) & 0xFF
 *                      byte 1: ((distance - 1) >> 8) & 0x0F
 *                              | (length - 3) << 4
 *
 *       distance is 1..4096 and length is 3..18.  Copying may overlap
 *       (the decoder copies one byte at a time).
 *
 *   .apk (multi-file):
 *       u8 file_count (1..255)
 *       for each file:
 *           member name, terminated by '\n' (1..29 bytes)
 *           u32be packed size of the member's .ask stream
 *       for each file:
 *           packed size bytes of the member's .ask stream
 *
 * The format stores the first three output bytes in the header, so only
 * inputs of 3..268435456 bytes can be represented.  A 3-byte .ask output
 * is 7 bytes long; XacRett's UnPack_ask wrapper rejects files shorter
 * than 8 bytes, so the single-file mode adds one ignored padding byte.
 * APK members are passed straight to UnPack and do not need that byte.
 *
 * Build with any C89 compiler, for example:
 *     cl /TC /Za /W3 /O2 askpack.c
 *     cc -std=c89 -pedantic -O2 -o askpack askpack.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ASKPACK_MAX_INPUT   0x10000000UL
#define ASKPACK_WINDOW      4096u
#define ASKPACK_MAX_MATCH   18u
#define ASKPACK_HASH_BITS   16
#define ASKPACK_HASH_SIZE   (1u << ASKPACK_HASH_BITS)
#define ASKPACK_MAX_CHAIN   128u
#define ASKPACK_NONE        ((unsigned long)-1)

typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} AskBuf;

typedef struct {
    unsigned long *head;
    unsigned long *prev;
} AskFinder;

typedef struct {
    char *name;
    unsigned char *packed;
    size_t packed_len;
} ApkMember;

static int ask_buf_reserve(AskBuf *b, size_t add)
{
    size_t need;
    size_t cap;
    unsigned char *p;

    if (add > (size_t)-1 - b->len)
        return 0;
    need = b->len + add;
    if (need <= b->cap)
        return 1;

    cap = b->cap ? b->cap : 256;
    while (cap < need) {
        if (cap > (size_t)-1 / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    p = (unsigned char *)realloc(b->data, cap);
    if (!p)
        return 0;
    b->data = p;
    b->cap = cap;
    return 1;
}

static int ask_buf_put(AskBuf *b, unsigned char c)
{
    if (!ask_buf_reserve(b, 1))
        return 0;
    b->data[b->len++] = c;
    return 1;
}

static unsigned int ask_hash3(const unsigned char *p)
{
    unsigned long v;

    v = ((unsigned long)p[0] << 16)
      | ((unsigned long)p[1] << 8)
      | (unsigned long)p[2];
    v ^= v >> 7;
    v *= 0x9E3779B1UL;
    return (unsigned int)((v >> 16) & (unsigned long)(ASKPACK_HASH_SIZE - 1u));
}

static void ask_finder_init(AskFinder *f)
{
    unsigned int i;

    for (i = 0; i < ASKPACK_HASH_SIZE; i++)
        f->head[i] = ASKPACK_NONE;
    for (i = 0; i < ASKPACK_WINDOW; i++)
        f->prev[i] = ASKPACK_NONE;
}

static void ask_insert(AskFinder *f, const unsigned char *data,
                       size_t n, unsigned long pos)
{
    unsigned int h;

    if ((size_t)pos + 2 >= n)
        return;
    h = ask_hash3(data + (size_t)pos);
    f->prev[pos & (unsigned long)(ASKPACK_WINDOW - 1u)] = f->head[h];
    f->head[h] = pos;
}

static size_t ask_find_match(const AskFinder *f, const unsigned char *data,
                             size_t n, unsigned long pos,
                             unsigned int *dist_out)
{
    unsigned long c;
    unsigned long limit;
    unsigned long next;
    unsigned int h;
    unsigned int steps;
    size_t best_len;
    unsigned int best_dist;
    size_t remain;
    size_t max_len;

    best_len = 0;
    best_dist = 0;
    if ((size_t)pos + 2 >= n)
        return 0;

    remain = n - (size_t)pos;
    max_len = remain < (size_t)ASKPACK_MAX_MATCH
            ? remain : (size_t)ASKPACK_MAX_MATCH;
    if (max_len < 3)
        return 0;

    h = ask_hash3(data + (size_t)pos);
    c = f->head[h];
    limit = pos > (unsigned long)ASKPACK_WINDOW
          ? pos - (unsigned long)ASKPACK_WINDOW : 0UL;
    steps = 0;

    while (c != ASKPACK_NONE && c < pos && c >= limit
           && steps < ASKPACK_MAX_CHAIN) {
        const unsigned char *src;
        const unsigned char *dst;

        src = data + (size_t)c;
        dst = data + (size_t)pos;
        if (src[0] == dst[0] && src[1] == dst[1] && src[2] == dst[2]) {
            size_t len;

            len = 3;
            while (len < max_len && src[len] == dst[len])
                len++;
            if (len > best_len) {
                best_len = len;
                best_dist = (unsigned int)(pos - c);
                if (best_len == max_len)
                    break;
            }
        }
        next = f->prev[c & (unsigned long)(ASKPACK_WINDOW - 1u)];
        if (next == ASKPACK_NONE || next >= c)
            break;
        c = next;
        steps++;
    }

    if (best_len >= 3) {
        *dist_out = best_dist;
        return best_len;
    }
    return 0;
}

/*
 * Compress one buffer into a complete .ask stream (without the extra
 * padding byte used by the single-file command).
 */
static int ask_compress(const unsigned char *data, size_t n, AskBuf *out)
{
    AskFinder finder;
    unsigned long next_ins;
    unsigned long pos;
    unsigned int bit;
    unsigned int i;
    size_t flag_pos;
    size_t best_len;
    size_t next_len;
    unsigned int best_dist;
    unsigned int next_dist;
    int ok;

    out->data = NULL;
    out->len = 0;
    out->cap = 0;
    finder.head = NULL;
    finder.prev = NULL;

    if (n < 3 || n > (size_t)ASKPACK_MAX_INPUT)
        return 0;

    finder.head = (unsigned long *)malloc(sizeof(unsigned long)
                                          * (size_t)ASKPACK_HASH_SIZE);
    finder.prev = (unsigned long *)malloc(sizeof(unsigned long)
                                          * (size_t)ASKPACK_WINDOW);
    if (!finder.head || !finder.prev) {
        free(finder.head);
        free(finder.prev);
        return 0;
    }
    ask_finder_init(&finder);

    ok = 1;
    if (ok) ok = ask_buf_put(out, (unsigned char)((unsigned long)n & 0xFFUL));
    if (ok) ok = ask_buf_put(out, (unsigned char)(((unsigned long)n >> 8) & 0xFFUL));
    if (ok) ok = ask_buf_put(out, (unsigned char)(((unsigned long)n >> 16) & 0xFFUL));
    if (ok) ok = ask_buf_put(out, (unsigned char)(((unsigned long)n >> 24) & 0xFFUL));
    for (i = 0; ok && i < 3; i++)
        ok = ask_buf_put(out, data[i]);

    if (!ok) {
        free(finder.head);
        free(finder.prev);
        free(out->data);
        out->data = NULL;
        out->len = 0;
        out->cap = 0;
        return 0;
    }

    next_ins = 0;
    while (next_ins < 3UL && (size_t)next_ins < n) {
        ask_insert(&finder, data, n, next_ins);
        next_ins++;
    }

    pos = 3;
    bit = 0;
    flag_pos = 0;

    while (pos < (unsigned long)n && ok) {
        if (bit == 0) {
            flag_pos = out->len;
            if (!ask_buf_put(out, 0)) {
                ok = 0;
                break;
            }
        }

        best_len = ask_find_match(&finder, data, n, pos, &best_dist);
        if (best_len >= 3) {
            /* Insert pos now; it is needed whether this token is a
               literal (lazy match) or a match. */
            while (next_ins <= pos && (size_t)next_ins < n) {
                ask_insert(&finder, data, n, next_ins);
                next_ins++;
            }

            next_len = 0;
            next_dist = 0;
            if (best_len < (size_t)ASKPACK_MAX_MATCH
                && (size_t)pos + best_len + 1 < n) {
                next_len = ask_find_match(&finder, data, n, pos + 1,
                                          &next_dist);
            }

            if (next_len > best_len) {
                if (!ask_buf_put(out, data[(size_t)pos])) {
                    ok = 0;
                    break;
                }
                pos++;
                bit = (bit + 1u) & 7u;
                continue;
            }

            out->data[flag_pos] |= (unsigned char)(1u << bit);
            if (!ask_buf_put(out,
                    (unsigned char)((best_dist - 1u) & 0xFFu))
                || !ask_buf_put(out,
                    (unsigned char)((((best_dist - 1u) >> 8) & 0x0Fu)
                        | (((unsigned int)best_len - 3u) << 4)))) {
                ok = 0;
                break;
            }
            pos += (unsigned long)best_len;
            while (next_ins < pos && (size_t)next_ins < n) {
                ask_insert(&finder, data, n, next_ins);
                next_ins++;
            }
        } else {
            while (next_ins <= pos && (size_t)next_ins < n) {
                ask_insert(&finder, data, n, next_ins);
                next_ins++;
            }
            if (!ask_buf_put(out, data[(size_t)pos])) {
                ok = 0;
                break;
            }
            pos++;
        }
        bit = (bit + 1u) & 7u;
    }

    free(finder.head);
    free(finder.prev);

    if (!ok) {
        free(out->data);
        out->data = NULL;
        out->len = 0;
        out->cap = 0;
        return 0;
    }
    return 1;
}

static int ask_read_file(const char *path, unsigned char **data, size_t *len)
{
    FILE *f;
    long sz;
    unsigned char *buf;
    size_t n;

    *data = NULL;
    *len = 0;
    f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "askpack: cannot open %s for reading\n", path);
        return 0;
    }
    if (fseek(f, 0L, SEEK_END) != 0) {
        fprintf(stderr, "askpack: cannot seek %s\n", path);
        fclose(f);
        return 0;
    }
    sz = ftell(f);
    if (sz < 0) {
        fprintf(stderr, "askpack: cannot determine size of %s\n", path);
        fclose(f);
        return 0;
    }
    if (sz < 3L || sz > (long)ASKPACK_MAX_INPUT) {
        fprintf(stderr, "askpack: %s: input must be 3..%lu bytes\n",
                path, (unsigned long)ASKPACK_MAX_INPUT);
        fclose(f);
        return 0;
    }
    if (fseek(f, 0L, SEEK_SET) != 0) {
        fprintf(stderr, "askpack: cannot rewind %s\n", path);
        fclose(f);
        return 0;
    }

    n = (size_t)sz;
    buf = (unsigned char *)malloc(n);
    if (!buf) {
        fprintf(stderr, "askpack: out of memory reading %s\n", path);
        fclose(f);
        return 0;
    }
    if (fread(buf, 1, n, f) != n) {
        fprintf(stderr, "askpack: cannot read %s\n", path);
        free(buf);
        fclose(f);
        return 0;
    }
    if (fclose(f) != 0) {
        fprintf(stderr, "askpack: cannot close %s\n", path);
        free(buf);
        return 0;
    }
    *data = buf;
    *len = n;
    return 1;
}

static int ask_compress_file(const char *path, AskBuf *out)
{
    unsigned char *src;
    size_t src_len;
    int ok;

    if (!ask_read_file(path, &src, &src_len))
        return 0;
    ok = ask_compress(src, src_len, out);
    free(src);
    if (!ok)
        fprintf(stderr, "askpack: %s: compression failed\n", path);
    return ok;
}

static int ask_write_file(const char *path, const unsigned char *data,
                          size_t len)
{
    FILE *f;
    int ok;

    f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "askpack: cannot open %s for writing\n", path);
        return 0;
    }
    ok = 1;
    if (len != 0 && fwrite(data, 1, len, f) != len)
        ok = 0;
    if (fclose(f) != 0)
        ok = 0;
    if (!ok) {
        fprintf(stderr, "askpack: write failed: %s\n", path);
        remove(path);
    }
    return ok;
}

static int ask_put_be32(FILE *f, unsigned long v)
{
    unsigned char b[4];

    b[0] = (unsigned char)((v >> 24) & 0xFFUL);
    b[1] = (unsigned char)((v >> 16) & 0xFFUL);
    b[2] = (unsigned char)((v >> 8) & 0xFFUL);
    b[3] = (unsigned char)(v & 0xFFUL);
    return fwrite(b, 1, 4, f) == 4;
}

static char *ask_strdup(const char *s)
{
    size_t n;
    char *p;

    n = strlen(s) + 1;
    p = (char *)malloc(n);
    if (!p)
        return NULL;
    memcpy(p, s, n);
    return p;
}

static const char *ask_basename(const char *path)
{
    const char *base;
    const char *p;

    base = path;
    for (p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    return base;
}

static int ask_apk_name_ok(const char *name)
{
    size_t n;
    size_t i;

    n = strlen(name);
    if (n < 1 || n > 29)
        return 0;
    for (i = 0; i < n; i++) {
        if (name[i] == '\n')
            return 0;
    }
    return 1;
}

static int ask_write_apk(const char *path, const ApkMember *members, int count)
{
    FILE *f;
    int ok;
    int i;

    f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "askpack: cannot open %s for writing\n", path);
        return 0;
    }
    ok = 1;
    if (fputc(count & 0xFF, f) == EOF)
        ok = 0;
    for (i = 0; ok && i < count; i++) {
        size_t nl;

        nl = strlen(members[i].name);
        if (fwrite(members[i].name, 1, nl, f) != nl
            || fputc('\n', f) == EOF
            || !ask_put_be32(f, (unsigned long)members[i].packed_len))
            ok = 0;
    }
    for (i = 0; ok && i < count; i++) {
        if (members[i].packed_len != 0
            && fwrite(members[i].packed, 1, members[i].packed_len, f)
               != members[i].packed_len)
            ok = 0;
    }
    if (fclose(f) != 0)
        ok = 0;
    if (!ok) {
        fprintf(stderr, "askpack: write failed: %s\n", path);
        remove(path);
    }
    return ok;
}

static void ask_usage(FILE *f, const char *prog)
{
    fprintf(f,
        "usage: %s [-a] [-p] [-o output] input [input...]\n"
        "\n"
        "  -a, --apk       create a multi-file .apk archive\n"
        "  -p, --preserve  store the input paths as APK member names\n"
        "                  (default: basename only; 1..29 bytes max)\n"
        "  -o, --output    output file (default: input + .ask or .apk)\n"
        "  -h, --help      show this help\n"
        "\n"
        "Without -a exactly one input is packed into a single .ask stream.\n"
        "Input files must be 3..%lu bytes; the Neo_ASK format stores the\n"
        "first three bytes in its header.\n",
        prog, (unsigned long)ASKPACK_MAX_INPUT);
}

int main(int argc, char **argv)
{
    int apk;
    int preserve;
    int first_input;
    int i;
    int ninputs;
    int status;
    const char *out;
    char **inputs;
    char *default_out;
    AskBuf packed;
    ApkMember *members;

    apk = 0;
    preserve = 0;
    first_input = 1;
    ninputs = 0;
    out = NULL;
    default_out = NULL;
    members = NULL;
    status = 0;

    inputs = (char **)malloc(sizeof(*inputs)
                                   * (size_t)(argc > 1 ? argc : 1));
    if (!inputs) {
        fprintf(stderr, "askpack: out of memory\n");
        return 1;
    }

    for (i = 1; i < argc; i++) {
        char *arg;

        arg = argv[i];
        if (first_input && arg[0] == '-' && arg[1] != '\0') {
            if (strcmp(arg, "--") == 0) {
                first_input = 0;
            } else if (strcmp(arg, "-a") == 0
                       || strcmp(arg, "--apk") == 0) {
                apk = 1;
            } else if (strcmp(arg, "-p") == 0
                       || strcmp(arg, "--preserve") == 0) {
                preserve = 1;
            } else if (strcmp(arg, "-o") == 0
                       || strcmp(arg, "--output") == 0) {
                if (i + 1 >= argc) {
                    ask_usage(stderr, argv[0]);
                    free(inputs);
                    return 2;
                }
                out = argv[++i];
            } else if (strcmp(arg, "-h") == 0
                       || strcmp(arg, "--help") == 0) {
                ask_usage(stdout, argv[0]);
                free(inputs);
                return 0;
            } else {
                fprintf(stderr, "askpack: unknown option: %s\n", arg);
                ask_usage(stderr, argv[0]);
                free(inputs);
                return 2;
            }
        } else {
            first_input = 0;
            inputs[ninputs++] = arg;
        }
    }

    if (ninputs == 0) {
        ask_usage(stderr, argv[0]);
        free(inputs);
        return 2;
    }
    if (!apk && ninputs != 1) {
        fprintf(stderr,
                "askpack: single-file mode takes exactly one input "
                "(use -a for .apk)\n");
        free(inputs);
        return 2;
    }
    if (apk && ninputs > 255) {
        fprintf(stderr, "askpack: too many inputs for .apk (maximum 255)\n");
        free(inputs);
        return 2;
    }

    if (!out) {
        const char *ext;
        size_t len;

        ext = apk ? ".apk" : ".ask";
        len = strlen(inputs[0]) + strlen(ext) + 1;
        default_out = (char *)malloc(len);
        if (!default_out) {
            fprintf(stderr, "askpack: out of memory\n");
            free(inputs);
            return 1;
        }
        memcpy(default_out, inputs[0], strlen(inputs[0]));
        strcpy(default_out + strlen(inputs[0]), ext);
        out = default_out;
    }

    if (!apk) {
        if (!ask_compress_file(inputs[0], &packed)) {
            status = 1;
        } else {
            /* UnPack_ask rejects anything shorter than 8 bytes.  A
               3-byte input is the only stream that ends up at 7. */
            if (packed.len < 8 && !ask_buf_put(&packed, 0)) {
                fprintf(stderr, "askpack: out of memory\n");
                status = 1;
            } else if (!ask_write_file(out, packed.data, packed.len)) {
                status = 1;
            }
            free(packed.data);
        }
    } else {
        members = (ApkMember *)calloc((size_t)ninputs, sizeof(*members));
        if (!members) {
            fprintf(stderr, "askpack: out of memory\n");
            status = 1;
        } else {
            for (i = 0; i < ninputs; i++) {
                const char *stored;
                ApkMember *m;

                m = &members[i];
                stored = preserve ? inputs[i] : ask_basename(inputs[i]);
                if (!ask_apk_name_ok(stored)) {
                    fprintf(stderr,
                            "askpack: invalid APK member name \"%s\" "
                            "(1..29 bytes, no newline)\n", stored);
                    status = 1;
                    break;
                }
                if (!ask_compress_file(inputs[i], &packed)) {
                    status = 1;
                    break;
                }
                if (packed.len > (size_t)0xFFFFFFFFUL) {
                    fprintf(stderr, "askpack: %s: member too large\n",
                            inputs[i]);
                    free(packed.data);
                    status = 1;
                    break;
                }
                m->name = ask_strdup(stored);
                if (!m->name) {
                    fprintf(stderr, "askpack: out of memory\n");
                    free(packed.data);
                    status = 1;
                    break;
                }
                m->packed = packed.data;
                m->packed_len = packed.len;
            }
            if (status == 0 && !ask_write_apk(out, members, ninputs))
                status = 1;
            for (i = 0; i < ninputs; i++) {
                free(members[i].name);
                free(members[i].packed);
            }
            free(members);
        }
    }

    free(default_out);
    free(inputs);
    return status;
}
