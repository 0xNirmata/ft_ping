#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ft_ping.h"

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

typedef struct icmp_text_s {
	uint8_t type;
	uint8_t code;
	const char *text;
} icmp_text_t;

static const icmp_text_t g_icmp_texts[] = {
	{3, 0, "Destination Net Unreachable"},
	{3, 1, "Destination Host Unreachable"},
	{3, 2, "Destination Protocol Unreachable"},
	{3, 3, "Destination Port Unreachable"},
	{3, 4, "Fragmentation needed and DF set"},
	{3, 5, "Source Route Failed"},
	{3, 6, "Network Unknown"},
	{3, 7, "Host Unknown"},
	{3, 8, "Host Isolated"},
	{3, 11, "Destination Network Unreachable At This TOS"},
	{3, 12, "Destination Host Unreachable At This TOS"},
	{3, 13, "Packet Filtered"},
	{3, 14, "Precedence Violation"},
	{3, 15, "Precedence Cutoff"},
	{5, 0, "Redirect Network"},
	{5, 1, "Redirect Host"},
	{5, 2, "Redirect Type of Service and Network"},
	{5, 3, "Redirect Type of Service and Host"},
	{11, 0, "Time to live exceeded"},
	{11, 1, "Frag reassembly time exceeded"},
};

static const icmp_text_t g_icmp_plain[] = {
	{9, 0, "Router Advertisement"},
	{10, 0, "Router Discovery"},
	{14, 0, "Timestamp Reply"},
	{15, 0, "Information Request"},
	{16, 0, "Information Reply"},
	{18, 0, "Address Mask Reply"},
};

static const char *addr_to_str(struct in_addr addr, char *buf) {
	if (inet_ntop(AF_INET, &addr, buf, INET_ADDRSTRLEN) == NULL) {
		return "?";
	}
	return buf;
}

static unsigned be16(const uint8_t *p) {
	return (unsigned)(p[0] << 8 | p[1]);
}

static struct in_addr addr_at(const uint8_t *p) {
	struct in_addr addr;

	memcpy(&addr, p, sizeof(addr));
	return addr;
}

static const char *find_text(const icmp_text_t *table, size_t n, uint8_t type,
							 uint8_t code) {
	for (size_t i = 0; i < n; i++) {
		if (table[i].type == type && table[i].code == code) {
			return table[i].text;
		}
	}
	return NULL;
}

static const char *unknown_prefix(uint8_t type) {
	if (type == ICMP_TYPE_DEST_UNREACH) {
		return "Dest Unreachable";
	}
	if (type == ICMP_TYPE_REDIRECT) {
		return "Redirect";
	}
	return "Time exceeded";
}

static void print_coded_text(uint8_t type, uint8_t code) {
	const char *text = find_text(g_icmp_texts, COUNT_OF(g_icmp_texts), type, code);

	if (text != NULL) {
		printf("%s\n", text);
	} else {
		printf("%s, Unknown Code: %d\n", unknown_prefix(type), code);
	}
}

static void print_ip_dump(const uint8_t *q) {
	printf("IP Hdr Dump:\n ");
	for (int j = 0; j < 20; j++) {
		printf("%02x", q[j]);
		if (j % 2 == 1) {
			printf(" ");
		}
	}
	printf("\n");
}

static void print_ip_fields(const uint8_t *q, size_t qhlen) {
	char src[INET_ADDRSTRLEN];
	char dst[INET_ADDRSTRLEN];
	unsigned off = be16(q + 6);

	printf("Vr HL TOS  Len   ID Flg  off TTL Pro  cks      Src\tDst\tData\n");
	printf(" %1x  %1x  %02x", q[0] >> 4, q[0] & 0x0F, q[1]);
	printf(" %04x %04x", be16(q + 2), be16(q + 4));
	printf("   %1x %04x", off >> 13, off & 0x1fff);
	printf("  %02x  %02x %04x", q[8], q[9], be16(q + 10));
	printf(" %s ", addr_to_str(addr_at(q + 12), src));
	printf(" %s ", addr_to_str(addr_at(q + 16), dst));
	for (size_t i = IP_MIN_HEADER_SIZE; i < qhlen; i++) {
		printf("%02x", q[i]);
	}
	printf("\n");
}

static void print_quoted_icmp(const uint8_t *q, size_t qhlen) {
	const uint8_t *qi = q + qhlen;

	printf("ICMP: type %u, code %u, size %u", qi[0], qi[1],
		   (unsigned)(be16(q + 2) - qhlen));
	if (qi[0] == ICMP_TYPE_ECHO_REPLY || qi[0] == ICMP_TYPE_ECHO_REQUEST) {
		printf(", id 0x%04x, seq 0x%04x", be16(qi + 4), be16(qi + 6));
	}
	printf("\n");
}

static void print_quoted_ip(const packet_t *error) {
	const uint8_t *q = error->quoted_ip;
	size_t qhlen = (size_t)(q[0] & 0x0F) * 4;

	print_ip_fields(q, qhlen);
	print_quoted_icmp(q, qhlen);
}

static void print_plain_type(uint8_t type) {
	const char *text = find_text(g_icmp_plain, COUNT_OF(g_icmp_plain), type, 0);

	if (text != NULL) {
		printf("%s\n", text);
	} else {
		printf("Bad ICMP type: %d\n", type);
	}
}

static void print_param_problem(const packet_t *error) {
	char buf[INET_ADDRSTRLEN];

	printf("Parameter problem: IP address = %s\n",
		   addr_to_str(addr_at(error->icmp + 4), buf));
}

void print_ping_header(const ping_t *ping) {
	printf("PING %s (%s): %d data bytes", ping->hostname, ping->dest_ip,
		   PAYLOAD_SIZE);
	if (ping->opts.verbose) {
		printf(", id 0x%04x = %u", ping->ident, ping->ident);
	}
	printf("\n");
}

void print_echo_reply(const packet_t *reply, struct in_addr from, rtt_t rtt,
					  bool duplicate) {
	char buf[INET_ADDRSTRLEN];

	printf("%zu bytes from %s: icmp_seq=%u ttl=%u", reply->icmp_len,
		   addr_to_str(from, buf), reply->sequence, reply->ttl);
	if (rtt.valid) {
		printf(" time=%.3f ms", rtt.ms);
	}
	if (duplicate) {
		printf(" (DUP!)");
	}
	printf("\n");
}

void print_icmp_error(const packet_t *error, struct in_addr from, bool verbose) {
	char buf[INET_ADDRSTRLEN];

	printf("%zu bytes from %s: ", error->icmp_len, addr_to_str(from, buf));
	switch (error->type) {
	case ICMP_TYPE_DEST_UNREACH:
	case ICMP_TYPE_REDIRECT:
	case ICMP_TYPE_TIME_EXCEEDED:
		print_coded_text(error->type, error->code);
		if (verbose) {
			print_ip_dump(error->quoted_ip);
			print_quoted_ip(error);
		}
		break;
	case ICMP_TYPE_SOURCE_QUENCH:
		printf("Source Quench\n");
		if (verbose) {
			print_ip_dump(error->quoted_ip);
		}
		print_quoted_ip(error);
		break;
	case ICMP_TYPE_PARAM_PROBLEM:
		print_param_problem(error);
		if (verbose) {
			print_ip_dump(error->quoted_ip);
		}
		print_quoted_ip(error);
		break;
	default:
		print_plain_type(error->type);
	}
}

void print_packet_too_short(size_t len, struct in_addr from) {
	char buf[INET_ADDRSTRLEN];

	fprintf(stderr, "packet too short (%zu bytes) from %s\n", len,
			addr_to_str(from, buf));
}

void print_checksum_mismatch(struct in_addr from) {
	char buf[INET_ADDRSTRLEN];

	fprintf(stderr, "checksum mismatch from %s\n", addr_to_str(from, buf));
}

void print_statistics(const ping_t *ping) {
	const stats_t *s = &ping->stats;

	printf("--- %s ping statistics ---\n", ping->hostname);
	printf("%zu packets transmitted, ", s->transmitted);
	printf("%zu packets received, ", s->received);
	if (s->duplicates) {
		printf("+%zu duplicates, ", s->duplicates);
	}
	if (s->transmitted && s->received > s->transmitted) {
		printf("-- somebody is printing forged packets!");
	} else if (s->transmitted) {
		printf("%d%% packet loss", stats_loss_percent(s));
	}
	printf("\n");
	if (s->received && s->timed) {
		printf("round-trip min/avg/max/stddev = %.3f/%.3f/%.3f/%.3f ms\n",
			   s->min, stats_average(s), s->max, stats_stddev(s));
	}
}

void print_help(const char *program_name) {
	printf("Usage: \n");
	printf("\t%s [options] <destination>\n\n", program_name);
	printf("Options: \n\t-v verbose\n\t-h, -? detailed help\n\n");
	printf("Examples: \n");
	printf("\t%s -h\n", program_name);
	printf("\t%s 127.0.0.1\n", program_name);
	printf("\t%s -v 127.0.0.1\n\n", program_name);
}

void print_usage_hint(const char *program_name) {
	fprintf(stderr, "Try '%s -?' for more information.\n", program_name);
}

void print_error(const char *fmt, ...) {
	va_list args;

#ifdef DEBUG
	fprintf(stderr, "[" RED "ERROR" RESET "] ");
#endif
	fprintf(stderr, "ping: ");
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fprintf(stderr, "\n");
}

#ifdef DEBUG
void debug(const char *func, int line, const char *fmt, ...) {
	va_list args;

	fprintf(stderr, "[" DEBUG_TXT "] %s:%d: ", func, line);
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fprintf(stderr, "\n");
}

void print_bytes(const uint8_t *buf, size_t len) {
	fprintf(stderr, "Received %zu bytes:\n", len);
	for (size_t i = 0; i < len; i++) {
		fprintf(stderr, "%02x ", buf[i]);
		if ((i + 1) % 16 == 0) {
			fprintf(stderr, "\n");
		}
	}
	fprintf(stderr, "\n");
}
#endif
