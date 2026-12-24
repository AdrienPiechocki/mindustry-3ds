// The rest of a file, compressed with zlib by tools/convert.py, into a buffer of known size.
#include <stdio.h>
#include <stdlib.h>
#include <zlib.h>

static bool unpack(FILE *f, void *out, size_t size) {
    long at = ftell(f);
    fseek(f, 0, SEEK_END);
    long packed = ftell(f) - at;
    fseek(f, at, SEEK_SET);
    unsigned char *in = packed > 0 ? malloc(packed) : NULL;
    uLongf got = size;
    bool ok = in && fread(in, 1, packed, f) == (size_t)packed && uncompress(out, &got, in, packed) == Z_OK && got == size;
    free(in);
    return ok;
}
