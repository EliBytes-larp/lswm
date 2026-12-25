#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "lswm.h"

static void usage(const char *prog) {
	fprintf(stderr, "usage: %s [-s socket] command [args...]\n"
	                "examples: %s focus next\n"
	                "          %s workspace 3\n"
	                "          %s border_color '#ff0000' '#303030'\n",
	        prog, prog, prog, prog);
}

static int write_all(int fd, const char *data) {
	size_t len = strlen(data), off = 0;
	while (off < len) {
		ssize_t n = write(fd, data + off, len - off);
		if (n > 0) off += (size_t)n;
		else if (n < 0 && errno == EINTR) continue;
		else return -1;
	}
	return 0;
}

int main(int argc, char **argv) {
	const char *path = getenv("LSWM_SOCKET");
	if (!path || !*path) path = IPC_SOCKET_PATH;
	struct sockaddr_un addr;
	int argi = 1;
	while (argi < argc && !strcmp(argv[argi], "-s")) {
		if (argi + 1 >= argc) { usage(argv[0]); return 2; }
		path = argv[argi + 1];
		argi += 2;
	}
	if (argi >= argc) { usage(argv[0]); return 2; }
	if (strlen(path) >= sizeof(addr.sun_path)) { fprintf(stderr, "%s: socket path too long\n", argv[0]); return 1; }
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) { perror("socket"); return 1; }
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	memcpy(addr.sun_path, path, strlen(path) + 1);
	if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		fprintf(stderr, "%s: cannot connect to %s: %s\n", argv[0], path, strerror(errno));
		close(fd);
		return 1;
	}
	int failed = 0;
	for (int i = argi; i < argc && !failed; i++) {
		if (write_all(fd, argv[i]) < 0 || write_all(fd, i + 1 < argc ? " " : "\n") < 0) {
			fprintf(stderr, "%s: write failed: %s\n", argv[0], strerror(errno));
			failed = 1;
		}
	}
	if (failed) { close(fd); return 1; }
	(void)shutdown(fd, SHUT_WR);
	char prefix[7] = "";
	size_t plen = 0;
	ssize_t n = 0;
	for (;;) {
		char buf[1024];
		n = read(fd, buf, sizeof(buf));
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		if (plen < 6) {
			size_t take = (size_t)n < 6 - plen ? (size_t)n : 6 - plen;
			memcpy(prefix + plen, buf, take);
			plen += take;
			prefix[plen] = '\0';
		}
		if (fwrite(buf, 1, (size_t)n, stdout) != (size_t)n) break;
	}
	if (n < 0) { fprintf(stderr, "%s: read failed: %s\n", argv[0], strerror(errno)); failed = 1; }
	if (!strncmp(prefix, "error:", 6)) failed = 1;
	close(fd);
	return failed;
}
