#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "lswm.h"

static void usage(const char *prog)
{
	fprintf(stderr, "usage: %s [-s socket] command [args...]\n", prog);
	fprintf(stderr, "examples: %s focus next\n", prog);
	fprintf(stderr, "          %s workspace 3\n", prog);
	fprintf(stderr, "          %s border_color '#ff0000' '#303030'\n", prog);
}

static int write_all(int fd, const char *data, size_t len)
{
	size_t off = 0;

	while (off < len) {
		ssize_t n = write(fd, data + off, len - off);
		if (n > 0) {
			off += (size_t)n;
		} else if (n < 0 && errno == EINTR) {
			continue;
		} else {
			return -1;
		}
	}
	return 0;
}

int main(int argc, char **argv)
{
	const char *path = getenv("LSWM_SOCKET");
	struct sockaddr_un addr;
	char response[1024];
	char prefix[8];
	size_t prefix_len = 0;
	char *message;
	size_t message_len = 0;
	size_t off;
	ssize_t n;
	int argi = 1;
	int fd, failed = 0;

	if (!path)
		path = IPC_SOCKET_PATH;
	while (argi < argc && !strcmp(argv[argi], "-s")) {
		if (argi + 1 >= argc) {
			usage(argv[0]);
			return 2;
		}
		path = argv[argi + 1];
		argi += 2;
	}
	if (argi >= argc) {
		usage(argv[0]);
		return 2;
	}
	if (strlen(path) >= sizeof(addr.sun_path)) {
		fprintf(stderr, "%s: socket path too long\n", argv[0]);
		return 1;
	}

	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) {
		perror("socket");
		return 1;
	}
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	memcpy(addr.sun_path, path, strlen(path) + 1);
	if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		fprintf(stderr, "%s: cannot connect to %s: %s\n", argv[0], path,
		        strerror(errno));
		close(fd);
		return 1;
	}

	for (int i = argi; i < argc; i++)
		message_len += strlen(argv[i]) + 1;
	message = malloc(message_len + 1);
	if (!message) {
		close(fd);
		return 1;
	}
	off = 0;
	for (int i = argi; i < argc; i++) {
		size_t len = strlen(argv[i]);
		memcpy(message + off, argv[i], len);
		off += len;
		message[off++] = (i + 1 < argc) ? ' ' : '\n';
	}
	message[off] = '\0';

	if (write_all(fd, message, off) < 0) {
		fprintf(stderr, "%s: write failed: %s\n", argv[0], strerror(errno));
		free(message);
		close(fd);
		return 1;
	}
	free(message);

	(void)shutdown(fd, SHUT_WR);

	for (;;) {
		n = read(fd, response, sizeof(response));
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			break;
		if (prefix_len < sizeof(prefix) - 1) {
			size_t take = (size_t)n;
			if (take > sizeof(prefix) - 1 - prefix_len)
				take = sizeof(prefix) - 1 - prefix_len;
			memcpy(prefix + prefix_len, response, take);
			prefix_len += take;
			prefix[prefix_len] = '\0';
		}
		if (fwrite(response, 1, (size_t)n, stdout) != (size_t)n)
			break;
	}
	if (n < 0) {
		fprintf(stderr, "%s: read failed: %s\n", argv[0], strerror(errno));
		failed = 1;
	}
	if (!strncmp(prefix, "error:", 6))
		failed = 1;
	close(fd);
	return failed;
}
