#include "test.h"
#include <arpa/inet.h>
#include <limits.h>
#include <string.h>

#define IDENT 0x1234
#define SEQ 0x0102
#define TTL 57
#define DEST 0x0A000001u
#define OTHER_DEST 0x0A000002u

typedef struct err_spec_s {
	unsigned outer_ihl;
	unsigned quoted_ihl;
	uint16_t ident;
	uint32_t dest;
	uint8_t proto;
	size_t quoted_icmp_len;
} err_spec_t;

static void put16(uint8_t *p, uint16_t v) {
	p[0] = v >> 8;
	p[1] = v & 0xff;
}

static struct in_addr addr_of(uint32_t host) {
	struct in_addr a;

	a.s_addr = htonl(host);
	return a;
}

static size_t put_ip(uint8_t *b, unsigned ihl, uint8_t proto, uint32_t dst) {
	memset(b, 0, ihl * 4);
	b[0] = 0x40 | ihl;
	b[8] = TTL;
	b[9] = proto;
	b[12] = 10;
	b[15] = 99;
	b[16] = dst >> 24;
	b[17] = (dst >> 16) & 0xff;
	b[18] = (dst >> 8) & 0xff;
	b[19] = dst & 0xff;
	return ihl * 4;
}

static size_t put_icmp(uint8_t *p, uint8_t type, uint16_t ident, uint16_t seq,
					   const void *payload, size_t plen) {
	memset(p, 0, ICMP_HEADER_SIZE);
	p[0] = type;
	put16(p + 4, ident);
	put16(p + 6, seq);
	if (plen)
		memcpy(p + ICMP_HEADER_SIZE, payload, plen);
	put16(p + 2, icmp_checksum(p, ICMP_HEADER_SIZE + plen));
	return ICMP_HEADER_SIZE + plen;
}

static size_t build_reply(uint8_t *buf, unsigned ihl, uint8_t type,
						  const void *payload, size_t plen) {
	size_t hlen = put_ip(buf, ihl, 1, 0x0A000063);

	return hlen + put_icmp(buf + hlen, type, IDENT, SEQ, payload, plen);
}

static err_spec_t default_err(void) {
	err_spec_t s = {5, 5, IDENT, DEST, 1, 8};

	return s;
}

static size_t build_error(uint8_t *buf, const err_spec_t *s) {
	uint8_t quoted[8] = {ICMP_TYPE_ECHO_REQUEST, 0, 0, 0, 0, 0, 0, 0};
	size_t hlen = put_ip(buf, s->outer_ihl, 1, 0x0A000063);
	size_t off = hlen;

	memset(buf + off, 0, ICMP_HEADER_SIZE);
	buf[off] = ICMP_TYPE_TIME_EXCEEDED;
	off += ICMP_HEADER_SIZE;
	off += put_ip(buf + off, s->quoted_ihl, s->proto, s->dest);
	put16(quoted + 4, s->ident);
	put16(quoted + 6, SEQ);
	memcpy(buf + off, quoted, s->quoted_icmp_len);
	off += s->quoted_icmp_len;
	put16(buf + hlen + 2, icmp_checksum(buf + hlen, off - hlen));
	return off;
}

static packet_t classify_built_error(const err_spec_t *s) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_error(buf, s);

	return classify_packet(buf, len, IDENT, addr_of(DEST));
}

static void test_checksum_known_vector(void) {
	const uint8_t data[] = {0x08, 0x00, 0x00, 0x00, 0x12, 0x34, 0x00, 0x01};

	CHECK(icmp_checksum(data, sizeof data) == 0xE5CA);
}

static void test_checksum_odd_length_uses_last_byte_as_high_byte(void) {
	const uint8_t data[] = {0x01, 0x02, 0x03};

	CHECK(icmp_checksum(data, sizeof data) == 0xFBFD);
}

static void test_checksum_is_zero_over_valid_message(void) {
	const uint8_t data[] = {0x08, 0x00, 0xE5, 0xCA, 0x12, 0x34, 0x00, 0x01};

	CHECK(icmp_checksum(data, sizeof data) == 0);
}

static void test_build_echo_request_header_fields(void) {
	struct timespec t = {1, 2};
	icmp_t r = build_echo_request(0xABCD, 0x0102, t);

	CHECK(r.type == ICMP_TYPE_ECHO_REQUEST);
	CHECK(r.code == 0);
	CHECK(ntohs(r.identifier) == 0xABCD);
	CHECK(ntohs(r.sequence) == 0x0102);
}

static void test_build_echo_request_payload_holds_timestamp_then_pattern(void) {
	struct timespec t = {1234, 5678};
	icmp_t r = build_echo_request(1, 2, t);
	size_t bad = 0;

	CHECK(memcmp(r.payload, &t, sizeof t) == 0);
	for (size_t i = 16; i < PAYLOAD_SIZE; i++)
		bad += r.payload[i] != 0x10 + i;
	CHECK(bad == 0);
}

static void test_build_echo_request_checksum_verifies(void) {
	struct timespec t = {99, 7};
	icmp_t r = build_echo_request(0x1111, 0xFFFF, t);

	CHECK(icmp_checksum((const uint8_t *)&r, sizeof r) == 0);
}

static void test_classify_too_short_below_ip_header(void) {
	uint8_t buf[BUFFER_SIZE];

	build_reply(buf, 5, 0, NULL, 0);
	CHECK(classify_packet(buf, 19, IDENT, addr_of(DEST)).kind
		  == PACKET_TOO_SHORT);
}

static void test_classify_ihl_below_5_is_ignored(void) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_reply(buf, 5, 0, NULL, 0);

	buf[0] = 0x44;
	CHECK(classify_packet(buf, len, IDENT, addr_of(DEST)).kind
		  == PACKET_IGNORED);
}

static void test_classify_ihl_5_with_len_27_is_too_short(void) {
	uint8_t buf[BUFFER_SIZE];

	build_reply(buf, 5, 0, NULL, 0);
	CHECK(classify_packet(buf, 27, IDENT, addr_of(DEST)).kind
		  == PACKET_TOO_SHORT);
}

static void test_classify_echo_reply_fields(void) {
	uint8_t buf[BUFFER_SIZE];
	uint8_t data[16] = {0};
	size_t len = build_reply(buf, 5, 0, data, sizeof data);
	packet_t p = classify_packet(buf, len, IDENT, addr_of(DEST));

	CHECK(p.kind == PACKET_ECHO_REPLY);
	CHECK(p.sequence == SEQ);
	CHECK(p.ttl == TTL);
	CHECK(p.icmp_len == len - 20);
	CHECK(p.icmp == buf + 20);
	CHECK(p.checksum_ok);
}

static void test_classify_echo_reply_with_bad_checksum_is_flagged(void) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_reply(buf, 5, 0, NULL, 0);
	packet_t p;

	buf[20 + 2] ^= 0xFF;
	p = classify_packet(buf, len, IDENT, addr_of(DEST));
	CHECK(p.kind == PACKET_ECHO_REPLY);
	CHECK(!p.checksum_ok);
}

static void test_classify_echo_reply_other_identifier_is_ignored(void) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_reply(buf, 5, 0, NULL, 0);

	CHECK(classify_packet(buf, len, IDENT + 1, addr_of(DEST)).kind
		  == PACKET_IGNORED);
}

static void test_classify_echo_request_is_ignored(void) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_reply(buf, 5, ICMP_TYPE_ECHO_REQUEST, NULL, 0);

	CHECK(classify_packet(buf, len, IDENT, addr_of(DEST)).kind
		  == PACKET_IGNORED);
}

static void test_classify_outer_ip_options_move_icmp_to_offset_24(void) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_reply(buf, 6, 0, NULL, 0);
	packet_t p = classify_packet(buf, len, IDENT, addr_of(DEST));

	CHECK(p.kind == PACKET_ECHO_REPLY);
	CHECK(p.icmp == buf + 24);
	CHECK(p.icmp_len == len - 24);
}

static void test_classify_built_error_quoting_only_8_bytes(void) {
	uint8_t buf[BUFFER_SIZE];
	err_spec_t s = default_err();
	size_t len = build_error(buf, &s);
	packet_t p = classify_packet(buf, len, IDENT, addr_of(DEST));

	CHECK(p.kind == PACKET_ICMP_ERROR);
	CHECK(p.type == ICMP_TYPE_TIME_EXCEEDED);
	CHECK(p.code == 0);
	CHECK(p.sequence == SEQ);
	CHECK(p.quoted_ip == buf + 20 + 8);
	CHECK(p.quoted_len == len - 28);
}

static void test_classify_built_error_quoting_other_identifier_is_ignored(void) {
	err_spec_t s = default_err();

	s.ident = IDENT + 1;
	CHECK(classify_built_error(&s).kind == PACKET_IGNORED);
}

static void test_classify_built_error_quoting_other_destination_is_ignored(void) {
	err_spec_t s = default_err();

	s.dest = OTHER_DEST;
	CHECK(classify_built_error(&s).kind == PACKET_IGNORED);
}

static void test_classify_built_error_with_quoted_ip_options_is_recognised(void) {
	err_spec_t s = default_err();
	packet_t p;

	s.quoted_ihl = 6;
	p = classify_built_error(&s);
	CHECK(p.kind == PACKET_ICMP_ERROR);
	CHECK(p.sequence == SEQ);
}

static void test_classify_built_error_with_truncated_quote_is_ignored(void) {
	err_spec_t s = default_err();

	s.quoted_icmp_len = 7;
	CHECK(classify_built_error(&s).kind == PACKET_IGNORED);
	s = default_err();
	s.quoted_ihl = 6;
	s.quoted_icmp_len = 7;
	CHECK(classify_built_error(&s).kind == PACKET_IGNORED);
}

static void test_classify_built_error_quoting_non_icmp_is_ignored(void) {
	err_spec_t s = default_err();

	s.proto = 17;
	CHECK(classify_built_error(&s).kind == PACKET_IGNORED);
}

static void test_classify_built_error_quoting_echo_reply_is_ignored(void) {
	uint8_t buf[BUFFER_SIZE];
	err_spec_t s = default_err();
	size_t len = build_error(buf, &s);

	buf[20 + 8 + 20] = ICMP_TYPE_ECHO_REPLY;
	CHECK(classify_packet(buf, len, IDENT, addr_of(DEST)).kind
		  == PACKET_IGNORED);
}

static rtt_t rtt_for(const void *payload, size_t plen, struct timespec now) {
	uint8_t buf[BUFFER_SIZE];
	size_t len = build_reply(buf, 5, 0, payload, plen);
	packet_t p = classify_packet(buf, len, IDENT, addr_of(DEST));

	return compute_rtt(&p, now);
}

static void test_rtt_is_2_5_ms_for_known_timestamps(void) {
	struct timespec sent = {1, 0};
	struct timespec now = {1, 2500000};
	rtt_t r = rtt_for(&sent, sizeof sent, now);

	CHECK(r.valid);
	CHECK(near_equal(r.ms, 2.5, 1e-6));
}

static void test_rtt_invalid_when_payload_shorter_than_timespec(void) {
	uint8_t data[4] = {0};
	struct timespec now = {1, 0};

	CHECK(!rtt_for(data, sizeof data, now).valid);
	CHECK(!rtt_for(NULL, 0, now).valid);
}

static void test_rtt_invalid_when_sent_in_the_future(void) {
	struct timespec sent = {5, 0};
	struct timespec now = {1, 0};

	CHECK(!rtt_for(&sent, sizeof sent, now).valid);
}

static void test_rtt_invalid_for_extreme_sent_seconds(void) {
	struct timespec sent = {LONG_MIN, 0};
	struct timespec now = {1, 0};

	CHECK(!rtt_for(&sent, sizeof sent, now).valid);
}

static void test_rtt_invalid_when_nsec_out_of_range(void) {
	struct timespec sent = {1, 1000000000};
	struct timespec now = {5, 0};

	CHECK(!rtt_for(&sent, sizeof sent, now).valid);
}

static void run_checksum_and_build_tests(void) {
	test_checksum_known_vector();
	test_checksum_odd_length_uses_last_byte_as_high_byte();
	test_checksum_is_zero_over_valid_message();
	test_build_echo_request_header_fields();
	test_build_echo_request_payload_holds_timestamp_then_pattern();
	test_build_echo_request_checksum_verifies();
}

static void run_classify_tests(void) {
	test_classify_too_short_below_ip_header();
	test_classify_ihl_below_5_is_ignored();
	test_classify_ihl_5_with_len_27_is_too_short();
	test_classify_echo_reply_fields();
	test_classify_echo_reply_with_bad_checksum_is_flagged();
	test_classify_echo_reply_other_identifier_is_ignored();
	test_classify_echo_request_is_ignored();
	test_classify_outer_ip_options_move_icmp_to_offset_24();
	test_classify_built_error_quoting_only_8_bytes();
	test_classify_built_error_quoting_other_identifier_is_ignored();
	test_classify_built_error_quoting_other_destination_is_ignored();
	test_classify_built_error_with_quoted_ip_options_is_recognised();
	test_classify_built_error_with_truncated_quote_is_ignored();
	test_classify_built_error_quoting_non_icmp_is_ignored();
	test_classify_built_error_quoting_echo_reply_is_ignored();
}

void run_packet_tests(void) {
	run_checksum_and_build_tests();
	run_classify_tests();
	test_rtt_is_2_5_ms_for_known_timestamps();
	test_rtt_invalid_when_payload_shorter_than_timespec();
	test_rtt_invalid_when_sent_in_the_future();
	test_rtt_invalid_for_extreme_sent_seconds();
	test_rtt_invalid_when_nsec_out_of_range();
}
