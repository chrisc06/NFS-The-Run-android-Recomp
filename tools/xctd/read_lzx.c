/* In-memory LZX adapter for the same libmspack sources the local ReXGlue SDK uses.
   No file handles, archive writers or guest code. */
#include <stdlib.h>
#include <string.h>
#include <mspack.h>
#include <lzx.h>

struct stream {
    unsigned char *ptr;
    unsigned int left;
};
static int read_input(struct mspack_file *f, void *dest, int count) {
    struct stream *s = (struct stream *)f;
    if (count < 0) return -1;
    if ((unsigned int)count > s->left) count = (int)s->left;
    memcpy(dest, s->ptr, count);
    s->ptr += count;
    s->left -= count;
    return count;
}
static int write_output(struct mspack_file *f, void *src, int count) {
    struct stream *s = (struct stream *)f;
    if (count < 0 || (unsigned int)count > s->left) return -1;
    memcpy(s->ptr, src, count);
    s->ptr += count;
    s->left -= count;
    return count;
}
static void *allocate(struct mspack_system *s, size_t count) {
    (void)s;
    return calloc(1, count);
}
static void copy_bytes(void *src, void *dst, size_t size) {
    memcpy(dst, src, size);
}

#ifdef _WIN32
__declspec(dllexport)
#endif
int read_lzx(unsigned char *src, unsigned int src_size, unsigned char *dst,
             unsigned int dst_size, int window_bits) {
    struct mspack_system api = {0};
    struct stream in = {src, src_size}, out = {dst, dst_size};
    api.read = read_input;
    api.write = write_output;
    api.alloc = allocate;
    api.free = free;
    api.copy = copy_bytes;
    struct lzxd_stream *stream = lzxd_init(&api, (struct mspack_file *)&in,
        (struct mspack_file *)&out, window_bits, 0, 0x8000, dst_size, 0);
    if (!stream) return -1;
    int err = lzxd_decompress(stream, dst_size);
    lzxd_free(stream);
    return err ? err : (out.left ? -2 : 0);
}
