#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "ft_ping.h"

int open_socket(ping_t *ping) {
	ping->socket_fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
	if (ping->socket_fd < 0) {
		if (errno == EPERM || errno == EACCES)
			print_error("Lacking privilege for icmp socket.");
		else
			print_error("%s", strerror(errno));
		return -1;
	}
	PING_DEBUG("socket fd=%d ttl=%d", ping->socket_fd, ping->opts.ttl);
	if (ping->opts.ttl > 0
		&& setsockopt(ping->socket_fd, IPPROTO_IP, IP_TTL, &ping->opts.ttl,
					  sizeof(ping->opts.ttl)) < 0)
		print_error("setsockopt(IP_TTL): %s", strerror(errno));
	return 0;
}

void close_socket(ping_t *ping) {
	if (ping->socket_fd >= 0)
		close(ping->socket_fd);
	ping->socket_fd = -1;
}

int send_echo_request(ping_t *ping) {
	struct timespec now;
	icmp_t req;
	ssize_t n;

	if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
		print_error("clock_gettime: %s", strerror(errno));
		return -1;
	}
	req = build_echo_request(ping->ident, ping->next_sequence, now);
	PING_DEBUG("sending seq=%u", (unsigned)ping->next_sequence);
	n = sendto(ping->socket_fd, &req, sizeof(req), 0,
			   (const struct sockaddr *)&ping->dest_addr,
			   sizeof(ping->dest_addr));
	if (n < 0) {
		print_error("sending packet: %s", strerror(errno));
		return -1;
	}
	if ((size_t)n != sizeof(req))
		printf("ping: wrote %s %zu chars, ret=%zd\n", ping->hostname,
			   sizeof(req), n);
	stats_record_sent(&ping->stats, ping->next_sequence);
	ping->next_sequence++;
	return 0;
}

int wait_for_packet(const ping_t *ping) {
	fd_set readfds;
	int ret;

	FD_ZERO(&readfds);
	FD_SET(ping->socket_fd, &readfds);
	ret = pselect(ping->socket_fd + 1, &readfds, NULL, NULL, NULL,
				  &ping->wait_mask);
	if (ret > 0)
		return 1;
	if (ret < 0 && errno != EINTR) {
		print_error("select failed: %s", strerror(errno));
		return -1;
	}
	return 0;
}

int receive_packet(const ping_t *ping, received_t *rx) {
	struct sockaddr_in from;
	socklen_t from_len = sizeof(from);
	ssize_t n;

	n = recvfrom(ping->socket_fd, rx->buffer, sizeof(rx->buffer), 0,
				 (struct sockaddr *)&from, &from_len);
	if (n < 0) {
		if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
			return 0;
		print_error("recvfrom: %s", strerror(errno));
		return -1;
	}
	rx->length = (size_t)n;
	rx->from = from.sin_addr;
	return 1;
}
