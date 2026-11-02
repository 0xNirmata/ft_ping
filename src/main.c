#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "ft_ping.h"

static void init_ping(ping_t *ping) {
	memset(ping, 0, sizeof(*ping));
	ping->socket_fd = -1;
	ping->opts.ttl = DEFAULT_TTL;
	ping->ident = (uint16_t)(getpid() & 0xFFFF);
	stats_init(&ping->stats);
}

static void handle_reply(ping_t *ping, const packet_t *pkt,
						 const received_t *rx) {
	struct timespec now;
	rtt_t rtt = {false, 0};
	bool dup;

	if (clock_gettime(CLOCK_MONOTONIC, &now) == 0)
		rtt = compute_rtt(pkt, now);
	dup = stats_is_duplicate(&ping->stats, pkt->sequence);
	if (!pkt->checksum_ok)
		print_checksum_mismatch(rx->from);
	stats_record_reply(&ping->stats, pkt->sequence);
	if (rtt.valid)
		stats_record_rtt(&ping->stats, rtt.ms);
	print_echo_reply(pkt, rx->from, rtt, dup);
}

static void handle_packet(ping_t *ping, const received_t *rx) {
	packet_t pkt;

	PING_PRINT_BYTES(rx->buffer, rx->length);
	pkt = classify_packet(rx->buffer, rx->length, ping->ident,
						  ping->dest_addr.sin_addr);
	switch (pkt.kind) {
	case PACKET_TOO_SHORT:
		print_packet_too_short(rx->length, rx->from);
		break;
	case PACKET_ICMP_ERROR:
		print_icmp_error(&pkt, rx->from, ping->opts.verbose);
		break;
	case PACKET_ECHO_REPLY:
		handle_reply(ping, &pkt, rx);
		break;
	case PACKET_IGNORED:
		PING_DEBUG("ignored packet: kind=%d type=%u", (int)pkt.kind,
				   (unsigned)pkt.type);
		break;
	}
}

static int receive_and_handle(ping_t *ping) {
	received_t rx;
	int ret = receive_packet(ping, &rx);

	if (ret > 0)
		handle_packet(ping, &rx);
	return ret < 0 ? -1 : 0;
}

static int run(ping_t *ping) {
	int ret;

	if (send_echo_request(ping) < 0)
		return -1;
	if (start_timer() < 0) {
		print_error("setitimer: %s", strerror(errno));
		return -1;
	}
	while (!g_stop) {
		if (g_tick) {
			g_tick = 0;
			if (send_echo_request(ping) < 0)
				return -1;
		}
		ret = wait_for_packet(ping);
		if (ret < 0 || (ret > 0 && receive_and_handle(ping) < 0))
			return -1;
		if (ret > 0)
			deliver_pending_signals(ping);
	}
	return 0;
}

static int ping_main(int ac, char **av, ping_t *ping) {
	parse_result_t parsed;

	setvbuf(stdout, NULL, _IOLBF, 0);
	parsed = parse_options(ac, av, &ping->opts);
	if (parsed == PARSE_HELP) {
		print_help(av[0]);
		return 0;
	}
	if (parsed == PARSE_ERROR) {
		print_usage_hint(av[0]);
		return EXIT_USAGE;
	}
	if (open_socket(ping) < 0 || resolve_target(ping) < 0
		|| setup_signals(ping) < 0)
		return 1;
	print_ping_header(ping);
	if (run(ping) < 0)
		return 1;
	print_statistics(ping);
	return ping->stats.received == 0 ? 1 : 0;
}

int main(int ac, char **av) {
	ping_t ping;
	int status;

	init_ping(&ping);
	status = ping_main(ac, av, &ping);
	close_socket(&ping);
	return status;
}
