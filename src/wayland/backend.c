#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/param.h>

int get_errno(void)
{
	return errno;
}

int64_t open_local_socket(int64_t len, char path[len])
{
	struct sockaddr_un addr = {
		.sun_family = AF_LOCAL,
	};
	int fd = -1;

	if (len > sizeof(addr.sun_path))
		goto end;

	fd = socket(PF_LOCAL, SOCK_STREAM, 0);

	if (fd < 0) 
		goto end;

	memcpy(addr.sun_path, path, len);
	socklen_t size = offsetof(struct sockaddr_un, sun_path) + len;

	if (connect(fd, (struct sockaddr *)&addr, size) < 0) {
		close(fd);
		fd = -1;
	}

end:
	return (int64_t)fd;
}

int64_t request_flush(int64_t fd,
		int64_t msg_len, void *msg_data,
		int64_t fds_len, int fds[fds_len / sizeof(int)])
{
	struct iovec iov = {
		.iov_base = msg_data,
		.iov_len = msg_len,
	};

	struct msghdr msg = {
		.msg_name = NULL,
		.msg_namelen = 0,
		.msg_iov = &iov,
		.msg_iovlen = 1,
		.msg_control = malloc(CMSG_SPACE(fds_len)),
		.msg_controllen = CMSG_SPACE(fds_len),
	};
	struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
	cmsg->cmsg_level = SOL_SOCKET;
	cmsg->cmsg_type = SCM_RIGHTS;
	cmsg->cmsg_len = CMSG_LEN(fds_len);
	memcpy(CMSG_DATA(cmsg), fds, fds_len);

retry: ;
	ssize_t len = sendmsg((int)fd, &msg, MSG_NOSIGNAL | MSG_DONTWAIT);

	if (len == -1 && errno == EINTR)
		goto retry;

	free(msg.msg_control);
	return len;
}

/*
 * The 28 is directly stolen from libwayland (I have no idea why they used it)
 * Technically 20 should also work since events and requests are only allowed 
 * to have upto 20 arguments and each fd is a argument
 */
#define CLEN (CMSG_LEN(28 * sizeof(int32_t)))

static char cmsg[CLEN];

static int64_t _num_received_fds;

int64_t num_received_fds(void)
{
	int64_t t = _num_received_fds;
	_num_received_fds = 0;
	return t;
}

int64_t receive(int64_t sock_fd,
		void *base0, int64_t len0,
		void *base1, int64_t len1,
		int *fds_base0, int64_t fds_len0,
		int *fds_base1, int64_t fds_len1)
{
	struct iovec iovs[2] = {
		{
			.iov_base = base0,
			.iov_len = len0,
		},
		{
			.iov_base = base1,
			.iov_len = len1,
		},
	};
	struct msghdr msg = {
		.msg_name = NULL,
		.msg_namelen = 0,
		.msg_iov = iovs,
		.msg_iovlen = 1 + !!iovs[1].iov_len,
		.msg_control = cmsg,
		.msg_controllen = sizeof(cmsg),
	};

retry:
	;
	ssize_t len = recvmsg((int)sock_fd, &msg, MSG_DONTWAIT);

	if (len == -1) {
		switch (errno) {
		case EINTR:
			goto retry;
		case EAGAIN:
			return 0;
		default:
			perror("recvmsg");
			return -1;
		}
	}

	fds_len0 /= sizeof(int);
	fds_len1 /= sizeof(int);

	for (struct cmsghdr *ch = CMSG_FIRSTHDR(&msg); ch; ch = CMSG_NXTHDR(&msg, ch)) {
		if (!(ch->cmsg_level == SOL_SOCKET && ch->cmsg_type == SCM_RIGHTS))
			continue;

		size_t size = (ch->cmsg_len - CMSG_LEN(0)) / sizeof(int);
		int *fds = (int *)CMSG_DATA(ch),
		    *fds_end = fds + size;
		size_t size0 = MIN(size, fds_len0),
		       size1 = size0 < size ? MIN(size - size0, fds_len1) : 0;

		for (size_t i = 0; i < size0; i++)
			*fds_base0++ = *fds++;

		fds_len0 -= size0;
		_num_received_fds += size0;

		for (size_t i = 0; i < size1; i++)
			*fds_base1++ = *fds++;

		fds_len1 -= size1;
		_num_received_fds += size1;

		while (fds < fds_end) 
			close(*fds++);
	}

	return len;
}
