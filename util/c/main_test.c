#define _GNU_SOURCE          /* for memmem; safe to drop if you use the helper */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <signal.h>
#include <errno.h>

#define BUFF_SIZE (12 * 1024)

volatile sig_atomic_t run = 1;

static void handler(int sig)
{
    (void)sig;
    run = 0;
}

/* Portable substring search within a fixed-length buffer.
   Returns pointer to first occurrence of needle in haystack[0..len), or NULL. */
static const char *find_bytes(const char *hay, size_t len,
                              const char *needle, size_t nlen)
{
    if (nlen == 0 || nlen > len)
        return NULL;
    for (size_t i = 0; i + nlen <= len; i++) {
        if (memcmp(hay + i, needle, nlen) == 0)
            return hay + i;
    }
    return NULL;
}

static int valid_input(int argc, char **argv)
{
    if (argc < 3)
        return -1;
    if (strstr(argv[1], "dev") == NULL)
        return -1;
    return 0;
}

static int get_baud(int baud)
{
    switch (baud) {
    case 9600:   return B9600;
    case 19200:  return B19200;
    case 38400:  return B38400;
    case 57600:  return B57600;
    case 115200: return B115200;
    case 230400: return B230400;
    default:     return -1;
    }
}

static int config_port(int fd, const char *baud_arg)
{
    struct termios opt;
    int speed = get_baud(atoi(baud_arg));

    if (speed == -1) {
        fprintf(stderr, "Unsupported baud rate: %s\n", baud_arg);
        return -1;
    }
    if (tcgetattr(fd, &opt) == -1) {
        perror("tcgetattr");
        return -1;
    }

    opt.c_cflag = speed | CS8 | CLOCAL | CREAD;
    opt.c_iflag = IGNPAR;
    opt.c_oflag = 0;
    opt.c_lflag = 0;
    opt.c_cc[VMIN]  = 1;
    opt.c_cc[VTIME] = 0;

    if (tcflush(fd, TCIFLUSH) == -1) {
        perror("tcflush");
        return -1;
    }
    if (tcsetattr(fd, TCSANOW, &opt) == -1) {
        perror("tcsetattr");
        return -1;
    }
    return 0;
}

static void get_filename(char *name, size_t size)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (t == NULL || strftime(name, size, "data/%Y%m%d_%H%M%S.csv", t) == 0) {
        /* Fallback so the caller always has a usable name. */
        snprintf(name, size, "data/capture.csv");
    }
}

int main(int argc, char **argv)
{
    int fd = -1;
    int nbytes;
    FILE *csv = NULL;
    char msg[BUFF_SIZE];
    char filename[64] = {0};
    struct sigaction sig;

    if (valid_input(argc, argv)) {
        fprintf(stderr, "Usage: %s [port] [baud]\n", argv[0]);
        return 1;
    }

    /* --- Signal handling: no SA_RESTART so read() returns EINTR --- */
    memset(&sig, 0, sizeof sig);
    sig.sa_handler = handler;
    sigemptyset(&sig.sa_mask);
    sig.sa_flags = 0;
    if (sigaction(SIGINT, &sig, NULL) == -1 ||
        sigaction(SIGTERM, &sig, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    /* --- Open and configure the serial port --- */
    fd = open(argv[1], O_RDONLY | O_NOCTTY);
    if (fd < 0) {
        perror("open");
        return 1;
    }
    if (config_port(fd, argv[2]) == -1) {
        close(fd);
        return 1;
    }

    /* --- Open the CSV output --- */
    get_filename(filename, sizeof filename);
    csv = fopen(filename, "w");
    if (csv == NULL) {
        perror("fopen");
        close(fd);
        return 1;
    }
    /* Unbuffered: predictable writes, no big flush stall at shutdown. */
    if (setvbuf(csv, NULL, _IONBF, 0) != 0) {
        perror("setvbuf");
        fclose(csv);
        close(fd);
        return 1;
    }

    /* --- Phase 1: wait for the "PC" marker, preserving bytes after it --- */
    while (run) {
        nbytes = read(fd, msg, sizeof msg);
        if (nbytes < 0) {
            if (errno == EINTR)
                continue;
            perror("read");
            goto cleanup;
        }
        if (nbytes == 0)
            continue;

        const char *p = find_bytes(msg, (size_t)nbytes, "PC", 2);
        if (p != NULL) {
            size_t consumed = (size_t)(p - msg) + 2; /* skip past "PC" */
            if ((size_t)nbytes > consumed) {
                if (fwrite(msg + consumed, 1,
                           (size_t)nbytes - consumed, csv)
                    != (size_t)nbytes - consumed) {
                    perror("fwrite");
                    goto cleanup;
                }
            }
            break;              /* leave phase 1 */
        }
        /* No marker yet: discard this banner chunk (by design). */
    }

    if (!run)                  /* Ctrl+C arrived before the marker */
        goto cleanup;

    printf("Start\n");
    fflush(stdout);

    /* --- Phase 2: main capture loop --- */
    while (run) {
        nbytes = read(fd, msg, sizeof msg);
        if (nbytes < 0) {
            if (errno == EINTR)
                continue;      /* signal arrived; re-check run */
            perror("read");
            break;
        }
        if (nbytes == 0)
            continue;          /* nothing this round */
        if (fwrite(msg, 1, (size_t)nbytes, csv) != (size_t)nbytes) {
            perror("fwrite");
            break;
        }
    }

cleanup:
    /* --- Drain whatever is still queued in the kernel TTY buffer ---
       Switch to non-blocking so the drain terminates on empty queue. */
    {
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags != -1)
            (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);

        for (;;) {
            nbytes = read(fd, msg, sizeof msg);
            if (nbytes > 0) {
                if (fwrite(msg, 1, (size_t)nbytes, csv)
                    != (size_t)nbytes) {
                    perror("fwrite");
                    break;
                }
                continue;
            }
            if (nbytes == 0)
                break;         /* EOF / hangup */
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;         /* queue empty */
            if (errno == EINTR)
                continue;
            perror("read (drain)");
            break;
        }
    }

    if (fclose(csv) != 0)
        perror("fclose");
    if (close(fd) == -1)
        perror("close");
    return 0;
}
