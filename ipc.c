#define _POSIX_C_SOURCE 200809L
#include "lswm.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static void set_nonblocking_cloexec(int fd)
{
	int flags = fcntl(fd, F_GETFL, 0);

	if (flags >= 0)
		(void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	flags = fcntl(fd, F_GETFD, 0);
	if (flags >= 0)
		(void)fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

static void queue_output(IpcClient *client, const char *text)
{
	size_t len = strlen(text);
	size_t pending;

	if (client->output_off > 0) {
		pending = client->output_len - client->output_off;
		memmove(client->output, client->output + client->output_off, pending);
		client->output_len = pending;
		client->output_off = 0;
	}
	if (client->output_len + len > IPC_OUTPUT_CAP) {
		client->closing = 1;
		return;
	}
	memcpy(client->output + client->output_len, text, len);
	client->output_len += len;
}

int ipc_init(Ipc *ipc, const char *path)
{
	struct sockaddr_un addr;
	struct stat st;
	int fd;

	memset(ipc, 0, sizeof(*ipc));
	ipc->listen_fd = -1;
	for (int i = 0; i < IPC_MAX_CLIENTS; i++)
		ipc->clients[i].fd = -1;

	if (!path || strlen(path) >= sizeof(addr.sun_path)) {
		errno = ENAMETOOLONG;
		return -1;
	}

	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	memcpy(addr.sun_path, path, strlen(path) + 1);

	if (lstat(path, &st) == 0) {
		int probe, alive;
		if (!S_ISSOCK(st.st_mode) || st.st_uid != getuid())
			return -1;

		probe = socket(AF_UNIX, SOCK_STREAM, 0);
		if (probe < 0)
			return -1;
		alive = connect(probe, (struct sockaddr *)&addr, sizeof(addr)) == 0;
		close(probe);
		if (alive) {
			errno = EADDRINUSE;
			return -1;
		}
		if (unlink(path) < 0)
			return -1;
	} else if (errno != ENOENT) {
		return -1;
	}

	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0)
		return -1;
	set_nonblocking_cloexec(fd);

	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		close(fd);
		return -1;
	}
	if (listen(fd, 8) < 0) {
		close(fd);
		unlink(path);
		return -1;
	}
	(void)chmod(path, 0600);
	ipc->listen_fd = fd;
	return 0;
}

void ipc_cleanup(Ipc *ipc, const char *path)
{
	int owned = ipc->listen_fd >= 0;

	for (int i = 0; i < IPC_MAX_CLIENTS; i++)
		ipc_close_client(&ipc->clients[i]);
	if (ipc->listen_fd >= 0) {
		close(ipc->listen_fd);
		ipc->listen_fd = -1;
	}
	if (owned && path)
		unlink(path);
}

void ipc_accept(Ipc *ipc)
{
	for (;;) {
		int fd = accept(ipc->listen_fd, NULL, NULL);
		int slot = -1;

		if (fd < 0) {
			if (errno == EINTR)
				continue;
			return;
		}
		set_nonblocking_cloexec(fd);
		for (int i = 0; i < IPC_MAX_CLIENTS; i++) {
			if (ipc->clients[i].fd < 0) {
				slot = i;
				break;
			}
		}
		if (slot < 0) {
			close(fd);
			continue;
		}
		memset(&ipc->clients[slot], 0, sizeof(ipc->clients[slot]));
		ipc->clients[slot].fd = fd;
	}
}

void ipc_read_client(IpcClient *client, IpcCommandFn command, void *context)
{
	char *start, *newline;
	size_t consumed = 0;
	ssize_t n;
	size_t used;

	if (client->fd < 0)
		return;
	n = read(client->fd, client->input + client->input_len,
	         IPC_INPUT_CAP - 1 - client->input_len);
	if (n > 0) {
		used = client->input_len + (size_t)n;
		client->input_len = used;
		while (consumed < used) {
			size_t line_len;
			char line[IPC_INPUT_CAP];
			char reply[256];

			start = client->input + consumed;
			newline = memchr(start, '\n', used - consumed);
			if (!newline)
				break;
			line_len = (size_t)(newline - start);
			if (line_len > 0 && start[line_len - 1] == '\r')
				line_len--;
			memcpy(line, start, line_len);
			line[line_len] = '\0';
			consumed += (size_t)(newline - start) + 1;
			if (line[0] == '\0')
				continue;
			reply[0] = '\0';
			command(line, reply, sizeof(reply), context);
			if (reply[0] != '\0')
				queue_output(client, reply);
		}
		if (consumed > 0) {
			memmove(client->input, client->input + consumed, used - consumed);
			client->input_len = used - consumed;
		}
		if (client->input_len == IPC_INPUT_CAP - 1) {
			queue_output(client, "error: command too long\n");
			client->input_len = 0;
		}
	} else if (n == 0) {
		client->closing = 1;
	} else if (errno != EAGAIN && errno != EINTR) {
		client->closing = 1;
	}
	ipc_flush_client(client);
}

void ipc_flush_client(IpcClient *client)
{
	while (client->fd >= 0 && client->output_off < client->output_len) {
		ssize_t n = write(client->fd, client->output + client->output_off,
		                  client->output_len - client->output_off);
		if (n > 0) {
			client->output_off += (size_t)n;
		} else if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
			return;
		} else {
			client->closing = 1;
			return;
		}
	}
	if (client->output_off == client->output_len)
		client->output_off = client->output_len = 0;
}

void ipc_close_client(IpcClient *client)
{
	if (client->fd >= 0)
		close(client->fd);
	client->fd = -1;
	client->input_len = 0;
	client->output_len = 0;
	client->output_off = 0;
	client->closing = 0;
}

int ipc_has_output(const IpcClient *client)
{
	return client->output_off < client->output_len;
}

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COMMAND_MAX_TOKENS 8
#define COMMAND_MAX_LEN 256

static int split(char *line, char *tokens[], int max)
{
	int count = 0;
	char *p = line;

	while (*p && count < max) {
		while (*p == ' ' || *p == '\t' || *p == '\r')
			p++;
		if (!*p)
			break;
		tokens[count++] = p;
		while (*p && *p != ' ' && *p != '\t' && *p != '\r')
			p++;
		if (*p)
			*p++ = '\0';
	}
	return count;
}

static void ok(char *reply, size_t reply_size, const char *what)
{
	snprintf(reply, reply_size, "ok: %s\n", what);
}

static int parse_int(const char *text, long min, long max, long *out)
{
	char *end = NULL;
	long value;

	errno = 0;
	value = strtol(text, &end, 10);
	if (errno != 0 || !end || end == text || *end != '\0' || value < min || value > max)
		return -1;
	*out = value;
	return 0;
}

void commands_execute(const char *line, const IpcActions *actions,
                      char *reply, size_t reply_size)
{
	char buffer[COMMAND_MAX_LEN];
	char *tokens[COMMAND_MAX_TOKENS];
	int count;
	long number;

	if (!line || !actions || !reply || reply_size == 0)
		return;
	reply[0] = '\0';
	if (strlen(line) >= sizeof(buffer)) {
		snprintf(reply, reply_size, "error: command too long\n");
		return;
	}
	memcpy(buffer, line, strlen(line) + 1);
	count = split(buffer, tokens, COMMAND_MAX_TOKENS);
	if (count == 0) {
		snprintf(reply, reply_size, "error: empty command\n");
		return;
	}

	if (!strcmp(tokens[0], "focus") && count == 2) {
		if (!strcmp(tokens[1], "next") && actions->focus_next) {
			actions->focus_next();
			ok(reply, reply_size, "focus next");
		} else if (!strcmp(tokens[1], "prev") && actions->focus_prev) {
			actions->focus_prev();
			ok(reply, reply_size, "focus prev");
		} else {
			snprintf(reply, reply_size, "error: usage: focus next|prev\n");
		}
	} else if (!strcmp(tokens[0], "close") && count == 1) {
		if (actions->close_focused) {
			actions->close_focused();
			ok(reply, reply_size, "close");
		}
	} else if (!strcmp(tokens[0], "fullscreen") && count == 1) {
		if (actions->toggle_fullscreen) {
			actions->toggle_fullscreen();
			ok(reply, reply_size, "fullscreen");
		}
	} else if (!strcmp(tokens[0], "workspace") && count == 2) {
		if (parse_int(tokens[1], 1, 9, &number) < 0) {
			snprintf(reply, reply_size, "error: workspace must be 1..9\n");
		} else if (actions->switch_workspace) {
			actions->switch_workspace((int)number - 1);
			snprintf(reply, reply_size, "ok: workspace %ld\n", number);
		}
	} else if (!strcmp(tokens[0], "border_width") && count == 2) {
		if (parse_int(tokens[1], 0, 64, &number) < 0) {
			snprintf(reply, reply_size, "error: border_width must be 0..64\n");
		} else if (actions->set_border_width &&
		           actions->set_border_width((unsigned int)number) == 0) {
			snprintf(reply, reply_size, "ok: border_width %ld\n", number);
		} else {
			snprintf(reply, reply_size, "error: cannot set border width\n");
		}
	} else if (!strcmp(tokens[0], "border_color") && count == 3) {
		if (actions->set_border_color &&
		    actions->set_border_color(tokens[1], tokens[2]) == 0)
			snprintf(reply, reply_size, "ok: border_color %s %s\n",
			         tokens[1], tokens[2]);
		else
			snprintf(reply, reply_size,
			         "error: invalid colour (use #RRGGBB or a named colour)\n");
	} else if (!strcmp(tokens[0], "quit") && count == 1) {
		if (actions->quit) {
			ok(reply, reply_size, "quit");
			actions->quit(0);
		}
	} else if (!strcmp(tokens[0], "restart") && count == 1) {
		if (actions->quit) {
			ok(reply, reply_size, "restart");
			actions->quit(1);
		}
	} else {
		snprintf(reply, reply_size,
		         "error: unknown command (focus next|prev, close, fullscreen, "
		         "workspace <1-9>, border_width <px>, border_color <hex> <hex>, "
		         "quit, restart)\n");
	}
}
