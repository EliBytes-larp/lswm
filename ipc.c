#define _POSIX_C_SOURCE 200809L
#include "lswm.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static void setflags(int fd) {
	int flags = fcntl(fd, F_GETFL, 0);
	if (flags >= 0) (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	flags = fcntl(fd, F_GETFD, 0);
	if (flags >= 0) (void)fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

static void queue_output(IpcClient *client, const char *text) {
	size_t len = strlen(text);
	if (client->output_off > 0) {
		size_t pending = client->output_len - client->output_off;
		memmove(client->output, client->output + client->output_off, pending);
		client->output_len = pending;
		client->output_off = 0;
	}
	if (client->output_len + len > IPC_OUTPUT_CAP) { client->closing = 1; return; }
	memcpy(client->output + client->output_len, text, len);
	client->output_len += len;
}

int ipc_init(Ipc *ipc, const char *path) {
	struct sockaddr_un addr; struct stat st; int fd;
	memset(ipc, 0, sizeof(*ipc));
	ipc->listen_fd = -1;
	for (int i = 0; i < IPC_MAX_CLIENTS; i++) ipc->clients[i].fd = -1;
	if (!path || strlen(path) >= sizeof(addr.sun_path)) { errno = ENAMETOOLONG; return -1; }
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	memcpy(addr.sun_path, path, strlen(path) + 1);
	if (lstat(path, &st) == 0) {
		int probe, alive;
		if (!S_ISSOCK(st.st_mode) || st.st_uid != getuid()) return -1;
		probe = socket(AF_UNIX, SOCK_STREAM, 0);
		if (probe < 0) return -1;
		alive = connect(probe, (struct sockaddr *)&addr, sizeof(addr)) == 0;
		close(probe);
		if (alive) { errno = EADDRINUSE; return -1; }
		if (unlink(path) < 0) return -1;
	} else if (errno != ENOENT) return -1;
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return -1;
	setflags(fd);
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
	if (listen(fd, 8) < 0) { close(fd); unlink(path); return -1; }
	(void)chmod(path, 0600);
	ipc->listen_fd = fd;
	return 0;
}

void ipc_cleanup(Ipc *ipc, const char *path) {
	int owned = ipc->listen_fd >= 0;
	for (int i = 0; i < IPC_MAX_CLIENTS; i++) ipc_close_client(&ipc->clients[i]);
	if (ipc->listen_fd >= 0) { close(ipc->listen_fd); ipc->listen_fd = -1; }
	if (owned && path) unlink(path);
}

void ipc_accept(Ipc *ipc) {
	for (;;) {
		int fd = accept(ipc->listen_fd, NULL, NULL);
		if (fd < 0) { if (errno == EINTR) continue; return; }
		setflags(fd);
		int slot = -1;
		for (int i = 0; i < IPC_MAX_CLIENTS; i++)
			if (ipc->clients[i].fd < 0) { slot = i; break; }
		if (slot < 0) { close(fd); continue; }
		memset(&ipc->clients[slot], 0, sizeof(ipc->clients[slot]));
		ipc->clients[slot].fd = fd;
	}
}

void ipc_read_client(IpcClient *client, IpcCmdFn command) {
	if (client->fd < 0) return;
	ssize_t n = read(client->fd, client->input + client->input_len, IPC_INPUT_CAP - 1 - client->input_len);
	if (n > 0) {
		size_t used = client->input_len + (size_t)n, consumed = 0;
		client->input_len = used;
		while (consumed < used) {
			char *start = client->input + consumed;
			char *newline = memchr(start, '\n', used - consumed);
			if (!newline) break;
			size_t line_len = (size_t)(newline - start);
			if (line_len > 0 && start[line_len - 1] == '\r') line_len--;
			char line[IPC_INPUT_CAP], reply[256];
			memcpy(line, start, line_len);
			line[line_len] = '\0';
			consumed += (size_t)(newline - start) + 1;
			if (line[0] == '\0') continue;
			reply[0] = '\0';
			command(line, reply, sizeof(reply));
			if (reply[0] != '\0') queue_output(client, reply);
		}
		if (consumed > 0) {
			memmove(client->input, client->input + consumed, used - consumed);
			client->input_len = used - consumed;
		}
		if (client->input_len == IPC_INPUT_CAP - 1) {
			queue_output(client, "error: command too long\n");
			client->input_len = 0;
		}
	} else if (n == 0) client->closing = 1;
	else if (errno != EAGAIN && errno != EINTR) client->closing = 1;
	ipc_flush_client(client);
}

void ipc_flush_client(IpcClient *client) {
	while (client->fd >= 0 && client->output_off < client->output_len) {
		ssize_t n = write(client->fd, client->output + client->output_off, client->output_len - client->output_off);
		if (n > 0) client->output_off += (size_t)n;
		else if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
		else { client->closing = 1; return; }
	}
	if (client->output_off == client->output_len) client->output_off = client->output_len = 0;
}

void ipc_close_client(IpcClient *client) {
	if (client->fd >= 0) close(client->fd);
	client->fd = -1;
	client->input_len = client->output_len = client->output_off = 0;
	client->closing = 0;
}

int ipc_has_output(const IpcClient *client) {
	return client->output_off < client->output_len;
}
