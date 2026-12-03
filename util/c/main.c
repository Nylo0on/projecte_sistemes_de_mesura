#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/unistd.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <stdint.h>

#define BUFF_SIZE (12*1024)

volatile sig_atomic_t run = 1;
volatile sig_atomic_t aux = 1;

void handler(int sig){ 
	run = 0;
}

int valid_input(int argc, char **argv){
	if(argc < 3)
		return -1;
	if(strstr(argv[1], "dev") == NULL || atoi(argv[2]) == 0)
		return -1;
	return 0;
}

int get_baud(int baud){
	switch(baud){
		case 9600: return B9600;
		case 19200:  return B19200;
        case 38400:  return B38400;
        case 57600:  return B57600;
        case 115200: return B115200;
        case 230400: return B230400;
	}
	return -1;
}

int config_port(struct termios *opt, char **argv, int fd){
	opt->c_cflag = get_baud(atoi(argv[2])) | CS8 | CLOCAL | CREAD;
	opt->c_iflag = IGNPAR;
	opt->c_oflag = 0;
	opt->c_lflag = 0;
	opt->c_cc[VMIN] = 1;
	opt->c_cc[VTIME] = 0;
	tcflush(fd, TCIFLUSH);
	tcsetattr(fd, TCSANOW, opt);

	return 0;
}

void get_filename(char *name){
	time_t now = time(NULL);
	struct tm *t = localtime(&now);
	strftime(name, 32, "data/%Y%m%d_%H%M%S.csv",t);
}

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

int main(int argc, char **argv){
	int fd, len, nbytes;
	FILE *csv;
	char msg[BUFF_SIZE] = {0}, filename[32] = {0};
	struct termios options;
	struct sigaction sig = {0};

	// Check before starting the program
	if(valid_input(argc, argv)){
		perror("Error with input");
		printf("%s [port] [baud]", argv[0]);
		return -1;
	}

	// Config stop signal
	sig.sa_handler = handler;
	sigemptyset(&sig.sa_mask);
	sig.sa_flags = 0;

	if(sigaction(SIGINT,&sig, NULL) == -1){
		printf("Error on sigaction");
		return -1;
	}

	// Opening the serial port
	fd = open(argv[1], O_RDONLY | O_NOCTTY);
	if(fd < 0){
		perror("Error opening port");
		return -1;
	}
	config_port(&options, argv, fd);

	// Opening the file to store the data
	get_filename(filename);
	csv = fopen(filename, "w");
	if(csv == NULL){
		printf("Error with the new file: %s", filename);
		return -1;
	}

	// Start the main loop
	while(aux){
		nbytes = read(fd, msg, sizeof(msg));
		if(strstr(msg, "PC") != NULL)
			aux = 0;
	}
	options.c_cc[VMIN] = (cc_t)11776;
	tcsetattr(fd, TCSANOW, &options);
	printf("Start\n");
	// TODO debug
	char *txt;
	int len;

	while(run){
		recv_decompress(fd, &txt, &len);
		if(len != 0){
			fwrite(txt, sizeof char, strlen(txt), csv);;
		}
		free(txt);
	}

	close(fd);
	fclose(csv);
	return 0;
}
