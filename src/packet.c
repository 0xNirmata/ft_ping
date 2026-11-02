#include "ft_ping.h"
#include <arpa/inet.h>
#include <string.h>

static uint16_t read_be16(const uint8_t *p) {
	return (uint16_t)((p[0] << 8) | p[1]);
}

uint16_t icmp_checksum(const uint8_t *data, size_t len) {
	uint32_t sum = 0;
	size_t i;

	for (i = 0; i + 1 < len; i += 2)
		sum += (uint32_t)(data[i] << 8 | data[i + 1]);
	if (i < len)
		sum += (uint32_t)(data[len - 1] << 8);
	while (sum >> 16)
		sum = (sum & 0xFFFF) + (sum >> 16);
	return (uint16_t)~sum;
}

icmp_t build_echo_request(uint16_t ident, uint16_t sequence,
						  struct timespec sent_at) {
	icmp_t req;

	memset(&req, 0, sizeof req);
	req.type = ICMP_TYPE_ECHO_REQUEST;
	req.identifier = htons(ident);
	req.sequence = htons(sequence);
	for (size_t i = 0; i < sizeof req.payload; i++)
		req.payload[i] = (uint8_t)(0x10 + i);
	memcpy(req.payload, &sent_at, sizeof sent_at);
	req.checksum = htons(icmp_checksum((const uint8_t *)&req, sizeof req));
	return req;
}

/* Length of the quoted IP header, 0 if the quote is not usable */
static size_t quoted_header_len(const uint8_t *quoted, size_t avail) {
	size_t qhlen;

	if (avail < IP_MIN_HEADER_SIZE)
		return 0;
	qhlen = (size_t)(quoted[0] & 0x0F) * 4;
	if (qhlen < IP_MIN_HEADER_SIZE || qhlen > IP_MAX_HEADER_SIZE)
		return 0;
	if (avail < qhlen + ICMP_HEADER_SIZE)
		return 0;
	return qhlen;
}

/* Turns pkt into PACKET_ICMP_ERROR if it quotes one of our echo requests */
static void classify_error(packet_t *pkt, uint16_t ident, struct in_addr dest) {
	const uint8_t *quoted = pkt->icmp + ICMP_HEADER_SIZE;
	size_t avail = pkt->icmp_len - ICMP_HEADER_SIZE;
	size_t qhlen = quoted_header_len(quoted, avail);

	if (qhlen == 0 || quoted[9] != IPPROTO_ICMP)
		return;
	if (memcmp(quoted + 16, &dest.s_addr, sizeof dest.s_addr) != 0)
		return;
	if (quoted[qhlen] != ICMP_TYPE_ECHO_REQUEST
		|| read_be16(quoted + qhlen + 4) != ident)
		return;
	pkt->kind = PACKET_ICMP_ERROR;
	pkt->sequence = read_be16(quoted + qhlen + 6);
	pkt->quoted_ip = quoted;
	pkt->quoted_len = avail;
}

static void classify_icmp(packet_t *pkt, uint16_t ident, struct in_addr dest) {
	if (pkt->type == ICMP_TYPE_ECHO_REPLY) {
		if (read_be16(pkt->icmp + 4) != ident)
			return;
		pkt->kind = PACKET_ECHO_REPLY;
		pkt->sequence = read_be16(pkt->icmp + 6);
		return;
	}
	if (pkt->type == ICMP_TYPE_ECHO_REQUEST
		|| pkt->type == ICMP_TYPE_TIMESTAMP
		|| pkt->type == ICMP_TYPE_ADDRESS)
		return;
	classify_error(pkt, ident, dest);
}

packet_t classify_packet(const uint8_t *buf, size_t len, uint16_t ident,
						 struct in_addr dest) {
	packet_t pkt;
	size_t hlen;

	memset(&pkt, 0, sizeof pkt);
	if (len < IP_MIN_HEADER_SIZE) {
		pkt.kind = PACKET_TOO_SHORT;
		return pkt;
	}
	hlen = (size_t)(buf[0] & 0x0F) * 4;
	if (hlen < IP_MIN_HEADER_SIZE)
		return pkt;
	if (len < hlen + ICMP_HEADER_SIZE) {
		pkt.kind = PACKET_TOO_SHORT;
		return pkt;
	}
	pkt.icmp = buf + hlen;
	pkt.icmp_len = len - hlen;
	pkt.ttl = buf[8];
	pkt.type = pkt.icmp[0];
	pkt.code = pkt.icmp[1];
	pkt.checksum_ok = icmp_checksum(pkt.icmp, pkt.icmp_len) == 0;
	classify_icmp(&pkt, ident, dest);
	return pkt;
}

rtt_t compute_rtt(const packet_t *reply, struct timespec now) {
	const rtt_t invalid = {false, 0};
	struct timespec sent;
	double ms;

	if (reply->icmp_len < ICMP_HEADER_SIZE
		|| reply->icmp_len - ICMP_HEADER_SIZE < sizeof sent)
		return invalid;
	memcpy(&sent, reply->icmp + ICMP_HEADER_SIZE, sizeof sent);
	if (sent.tv_sec < 0 || sent.tv_sec > now.tv_sec
		|| sent.tv_nsec < 0 || sent.tv_nsec >= 1000000000L)
		return invalid;
	ms = (double)(now.tv_sec - sent.tv_sec) * 1000.0
		+ (double)(now.tv_nsec - sent.tv_nsec) / 1e6;
	if (ms < 0)
		return invalid;
	return (rtt_t){true, ms};
}
