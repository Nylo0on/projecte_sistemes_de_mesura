#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <zlib.h>
#include <fcntl.h>
#include <termios.h>

/**
 * Read exactly n bytes from fd into buf.
 * Returns 0 on success, -1 on error/EOF.
 */
static int read_exact(int fd, void *buf, size_t n)
{
    uint8_t *p = buf;
    while (n > 0) {
        ssize_t r = read(fd, p, n);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return -1;   /* EOF */
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

/**
 * Receive one compressed packet from a serial fd and decompress it.
 *
 * @param fd        Open serial file descriptor (already in raw mode).
 * @param out       Address of a pointer that will receive a malloc'd,
 *                  NUL-terminated string containing the decompressed text.
 *                  The caller must free(*out).
 * @param out_len   Optional: if non-NULL, receives the decompressed length.
 *
 * @return 0 on success, -1 on error. On error, *out is left untouched.
 */
int recv_decompress(int fd, char **out, size_t *out_len)
{
    /* 1. Length header (4 bytes, little-endian) */
    uint8_t hdr[4];
    if (read_exact(fd, hdr, 4) != 0) {
        fprintf(stderr, "recv_decompress: short header\n");
        return -1;
    }
    uint32_t n = (uint32_t)hdr[0]
               | ((uint32_t)hdr[1] << 8)
               | ((uint32_t)hdr[2] << 16)
               | ((uint32_t)hdr[3] << 24);

    if (n == 0 || n > (16u * 1024u * 1024u)) {  /* sanity bound */
        fprintf(stderr, "recv_decompress: bad length %u\n", n);
        return -1;
    }

    /* 2. Compressed payload */
    uint8_t *comp = malloc(n);
    if (!comp) {
        fprintf(stderr, "recv_decompress: OOM (comp)\n");
        return -1;
    }
    if (read_exact(fd, comp, n) != 0) {
        fprintf(stderr, "recv_decompress: short payload\n");
        free(comp);
        return -1;
    }

    /* 3. Decompress into a generously sized buffer */
    size_t cap = 64 * 1024;
    uint8_t *buf = malloc(cap + 1);          /* +1 for NUL terminator */
    if (!buf) {
        fprintf(stderr, "recv_decompress: OOM (out)\n");
        free(comp);
        return -1;
    }

    z_stream zs = {0};
    zs.next_in   = comp;
    zs.avail_in  = n;
    zs.next_out  = buf;
    zs.avail_out = cap;

    if (inflateInit(&zs) != Z_OK) {
        fprintf(stderr, "recv_decompress: inflateInit failed\n");
        free(comp); free(buf);
        return -1;
    }
    int ret = inflate(&zs, Z_FINISH);
    if (ret != Z_STREAM_END) {
        fprintf(stderr, "recv_decompress: inflate failed (%d)\n", ret);
        inflateEnd(&zs);
        free(comp); free(buf);
        return -1;
    }
    size_t total = zs.total_out;
    inflateEnd(&zs);

    buf[total] = '\0';                        /* NUL-terminate */

    free(comp);
    *out = (char *)buf;
    if (out_len) *out_len = total;
    return 0;
}


int open_serial_raw(const char *dev)
{
    int fd = open(dev, O_RDONLY);
    if (fd < 0) return -1;

    struct termios tio;
    tcgetattr(fd, &tio);
    cfmakeraw(&tio);                          /* must be raw for binary */
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
    tcsetattr(fd, TCSANOW, &tio);
    return fd;
}

int main(void)
{
	FILE *csv;
    int fd = open_serial_raw("/dev/ttyUSB0");
    if (fd < 0) { perror("open"); return 1; }

    char *text = NULL;
    size_t len = 0;

	csv = fopen("data.log", "w");
    while(recv_decompress(fd, &text, &len) == 0) {
        printf("got %zu bytes:\n%s\n", len, text);
		fwrite(text, sizeof(char), len, csv);
        free(text);
        text = NULL;
    }
	fclose(csv);
    close(fd);
    return 0;
}
