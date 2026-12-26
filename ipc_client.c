#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "lswm.h"

static int wall(int fd, const char *s) {
	size_t len = strlen(s), off = 0;
	while (off < len) {
		ssize_t n = write(fd, s + off, len - off);
		if (n > 0) off += (size_t)n;
		else if (n < 0 && errno == EINTR) continue;
		else return -1;
	}
	return 0;
}

int main(int argc, char **argv) {
	const char *path = getenv("LSWM_SOCKET");
	struct sockaddr_un addr;
	int fd, argi = 1, failed = 0;
	char prefix[7] = "";
	size_t plen = 0;
	ssize_t n = 0;
	if (!path || !*path) path = IPC_SOCKET_PATH;
	while (argi < argc && !strcmp(argv[argi], "-s")) {
		if (argi + 1 >= argc) { fprintf(stderr, "usage: %s [-s socket] command [args...]\n", argv[0]); return 2; }
		path = argv[argi + 1]; argi += 2;
	}
	if (argi >= argc || strlen(path) >= sizeof(addr.sun_path)) { fprintf(stderr, "usage: %s [-s socket] command [args...]\n", argv[0]); return 2; }
	if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) { perror("socket"); return 1; }
	memset(&addr, 0, sizeof(addr)); addr.sun_family = AF_UNIX; memcpy(addr.sun_path, path, strlen(path) + 1);
	if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { fprintf(stderr, "%s: cannot connect to %s: %s\n", argv[0], path, strerror(errno)); close(fd); return 1; }
	for (int i = argi; i < argc && !failed; i++)
		if (wall(fd, argv[i]) < 0 || wall(fd, i + 1 < argc ? " " : "\n") < 0) { fprintf(stderr, "%s: write failed: %s\n", argv[0], strerror(errno)); failed = 1; }
	if (failed) { close(fd); return 1; }
	shutdown(fd, SHUT_WR);
	for (;;) {
		char buf[1024];
		n = read(fd, buf, sizeof(buf));
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		if (plen < 6) { size_t take = (size_t)n < 6 - plen ? (size_t)n : 6 - plen; memcpy(prefix + plen, buf, take); plen += take; prefix[plen] = '\0'; }
		if (fwrite(buf, 1, (size_t)n, stdout) != (size_t)n) break;
	}
	if (n < 0) { fprintf(stderr, "%s: read failed: %s\n", argv[0], strerror(errno)); failed = 1; }
	if (!strncmp(prefix, "error:", 6)) failed = 1;
	close(fd);
	return failed;
}
