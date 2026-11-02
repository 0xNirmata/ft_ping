#include "test.h"
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>

#define OUT_SIZE 1024
#define IDENT 0x1234
#define QUOTED_DEST 0x08080808u

typedef struct capture_s {
	int saved;
	int fds[2];
} capture_t;

static capture_t capture_start(void) {
	capture_t c;

	fflush(stdout);
	if (pipe(c.fds) != 0)
		abort();
	c.saved = dup(STDOUT_FILENO);
	dup2(c.fds[1], STDOUT_FILENO);
	close(c.fds[1]);
	return c;
}

static void capture_finish(capture_t *c, char *out, size_t size) {
	ssize_t n;

	fflush(stdout);
	dup2(c->saved, STDOUT_FILENO);
	close(c->saved);
	n = read(c->fds[0], out, size - 1);
	close(c->fds[0]);
	out[n < 0 ? 0 : n] = '\0';
}

static struct in_addr addr_of(uint32_t host) {
	struct in_addr a;

	a.s_addr = htonl(host);
	return a;
}

static void fill_stats(ping_t *p, size_t sent, size_t received) {
	memset(p, 0, sizeof *p);
	strcpy(p->hostname, "localhost");
	stats_init(&p->stats);
	for (size_t i = 0; i < sent; i++)
		stats_record_sent(&p->stats, (uint16_t)i);
	for (size_t i = 0; i < received; i++)
		stats_record_reply(&p->stats, (uint16_t)i);
}

static void statistics_output(const ping_t *p, char *out, size_t size) {
	capture_t c = capture_start();

	print_statistics(p);
	capture_finish(&c, out, size);
}

static void test_statistics_with_rtts_prints_round_trip_line(void) {
	ping_t p;
	char out[OUT_SIZE];

	fill_stats(&p, 3, 3);
	for (int i = 1; i <= 3; i++)
		stats_record_rtt(&p.stats, i);
	statistics_output(&p, out, sizeof out);
	CHECK(strcmp(out, "--- localhost ping statistics ---\n"
		"3 packets transmitted, 3 packets received, 0% packet loss\n"
		"round-trip min/avg/max/stddev = 1.000/2.000/3.000/0.816 ms\n") == 0);
}

static void test_statistics_prints_integer_loss_percent(void) {
	ping_t p;
	char out[OUT_SIZE];

	fill_stats(&p, 3, 2);
	statistics_output(&p, out, sizeof out);
	CHECK(strstr(out, "2 packets received, 33% packet loss\n") != NULL);
}

static void test_statistics_prints_duplicates(void) {
	ping_t p;
	char out[OUT_SIZE];

	fill_stats(&p, 3, 3);
	stats_record_reply(&p.stats, 0);
	statistics_output(&p, out, sizeof out);
	CHECK(strstr(out, "3 packets received, +1 duplicates, 0% packet loss\n")
		  != NULL);
}

static void test_statistics_flags_forged_packets_when_received_exceeds_sent(void) {
	ping_t p;
	char out[OUT_SIZE];

	fill_stats(&p, 1, 2);
	statistics_output(&p, out, sizeof out);
	CHECK(strstr(out, "2 packets received, "
		"-- somebody is printing forged packets!\n") != NULL);
}

static void test_statistics_omits_round_trip_when_nothing_received(void) {
	ping_t p;
	char out[OUT_SIZE];

	fill_stats(&p, 3, 0);
	statistics_output(&p, out, sizeof out);
	CHECK(strcmp(out, "--- localhost ping statistics ---\n"
		"3 packets transmitted, 0 packets received, 100% packet loss\n") == 0);
}

static void echo_reply_output(rtt_t rtt, bool dup, char *out, size_t size) {
	packet_t reply;
	capture_t c;

	memset(&reply, 0, sizeof reply);
	reply.kind = PACKET_ECHO_REPLY;
	reply.icmp_len = 64;
	reply.ttl = 64;
	reply.sequence = 1;
	c = capture_start();
	print_echo_reply(&reply, addr_of(0x7F000001), rtt, dup);
	capture_finish(&c, out, size);
}

static void test_echo_reply_line_with_time(void) {
	rtt_t rtt = {true, 2.5};
	char out[OUT_SIZE];

	echo_reply_output(rtt, false, out, sizeof out);
	CHECK(strcmp(out, "64 bytes from 127.0.0.1: icmp_seq=1 ttl=64 "
		"time=2.500 ms\n") == 0);
}

static void test_echo_reply_line_without_time_when_rtt_invalid(void) {
	rtt_t rtt = {false, 0.0};
	char out[OUT_SIZE];

	echo_reply_output(rtt, false, out, sizeof out);
	CHECK(strcmp(out, "64 bytes from 127.0.0.1: icmp_seq=1 ttl=64\n") == 0);
}

static void test_echo_reply_line_ends_with_dup_marker(void) {
	rtt_t rtt = {true, 2.5};
	char out[OUT_SIZE];

	echo_reply_output(rtt, true, out, sizeof out);
	CHECK(strcmp(out, "64 bytes from 127.0.0.1: icmp_seq=1 ttl=64 "
		"time=2.500 ms (DUP!)\n") == 0);
}

static void header_output(bool verbose, char *out, size_t size) {
	ping_t p;
	capture_t c;

	memset(&p, 0, sizeof p);
	strcpy(p.hostname, "localhost");
	strcpy(p.dest_ip, "127.0.0.1");
	p.opts.verbose = verbose;
	p.ident = 0x03a5;
	c = capture_start();
	print_ping_header(&p);
	capture_finish(&c, out, size);
}

static void test_ping_header_plain(void) {
	char out[OUT_SIZE];

	header_output(false, out, sizeof out);
	CHECK(strcmp(out, "PING localhost (127.0.0.1): 56 data bytes\n") == 0);
}

static void test_ping_header_verbose_shows_identifier(void) {
	char out[OUT_SIZE];

	header_output(true, out, sizeof out);
	CHECK(strcmp(out, "PING localhost (127.0.0.1): 56 data bytes, "
		"id 0x03a5 = 933\n") == 0);
}

/* Outer IP, 8 byte ICMP error header, quoted IP header, 8 quoted bytes */
static size_t build_error_packet(uint8_t *buf, uint8_t type, uint8_t code) {
	static const uint8_t outer[20] = {0x45, 0, 0, 56, 0, 0, 0, 0, 64, 1,
		0, 0, 10, 0, 0, 1, 10, 0, 0, 2};
	static const uint8_t quoted[28] = {0x45, 0x00, 0x00, 0x54, 0xab, 0xcd,
		0x40, 0x00, 0x40, 0x01, 0x12, 0x34, 0x0a, 0x00, 0x00, 0x02,
		0x08, 0x08, 0x08, 0x08, 0x08, 0x00, 0x00, 0x00, 0x12, 0x34,
		0x00, 0x07};

	memcpy(buf, outer, sizeof outer);
	memset(buf + 20, 0, ICMP_HEADER_SIZE);
	buf[20] = type;
	buf[21] = code;
	memcpy(buf + 28, quoted, sizeof quoted);
	return 56;
}

static void error_output(uint8_t type, uint8_t code, bool verbose,
						 char *out, size_t size) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_error_packet(buf, type, code);
	packet_t p = classify_packet(buf, len, IDENT, addr_of(QUOTED_DEST));
	capture_t c = capture_start();

	print_icmp_error(&p, addr_of(0x0A000001), verbose);
	capture_finish(&c, out, size);
}

static void test_error_port_unreachable_text(void) {
	char out[OUT_SIZE];

	error_output(3, 3, false, out, sizeof out);
	CHECK(strcmp(out, "36 bytes from 10.0.0.1: "
		"Destination Port Unreachable\n") == 0);
}

static void test_error_time_exceeded_text(void) {
	char out[OUT_SIZE];

	error_output(11, 0, false, out, sizeof out);
	CHECK(strcmp(out, "36 bytes from 10.0.0.1: Time to live exceeded\n") == 0);
}

static void test_error_unknown_code_text(void) {
	char out[OUT_SIZE];

	error_output(3, 10, false, out, sizeof out);
	CHECK(strcmp(out, "36 bytes from 10.0.0.1: "
		"Dest Unreachable, Unknown Code: 10\n") == 0);
}

static void test_error_verbose_dumps_quoted_ip_header(void) {
	char out[OUT_SIZE];

	error_output(11, 0, true, out, sizeof out);
	CHECK(strcmp(out, "36 bytes from 10.0.0.1: Time to live exceeded\n"
		"IP Hdr Dump:\n"
		" 4500 0054 abcd 4000 4001 1234 0a00 0002 0808 0808 \n"
		"Vr HL TOS  Len   ID Flg  off TTL Pro  cks      Src\tDst\tData\n"
		" 4  5  00 0054 abcd   2 0000  40  01 1234 10.0.0.2  8.8.8.8 \n"
		"ICMP: type 8, code 0, size 64, id 0x1234, seq 0x0007\n") == 0);
}

void run_output_tests(void) {
	test_statistics_with_rtts_prints_round_trip_line();
	test_statistics_prints_integer_loss_percent();
	test_statistics_prints_duplicates();
	test_statistics_flags_forged_packets_when_received_exceeds_sent();
	test_statistics_omits_round_trip_when_nothing_received();
	test_echo_reply_line_with_time();
	test_echo_reply_line_without_time_when_rtt_invalid();
	test_echo_reply_line_ends_with_dup_marker();
	test_ping_header_plain();
	test_ping_header_verbose_shows_identifier();
	test_error_port_unreachable_text();
	test_error_time_exceeded_text();
	test_error_unknown_code_text();
	test_error_verbose_dumps_quoted_ip_header();
}
