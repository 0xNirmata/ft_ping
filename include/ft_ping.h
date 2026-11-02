#ifndef FT_PING_H
#define FT_PING_H

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include <sys/types.h>
#include <netinet/in.h>

#define RESET "\033[0m"
#define BLACK "\033[30m"
#define RED "\033[31m"
#define GREEN "\033[32m"
#define YELLOW "\033[33m"
#define BLUE "\033[34m"
#define MAGENTA "\033[35m"
#define CYAN "\033[36m"
#define WHITE "\033[37m"

/* `make ttltest` builds with -DTTL_TEST: packets leave with TTL 1 */
#ifdef TTL_TEST
# define DEFAULT_TTL 1
#else
# define DEFAULT_TTL 0 /* 0 keeps the system default */
#endif

#define BUFFER_SIZE 1024
#define PAYLOAD_SIZE 56
#define ICMP_HEADER_SIZE 8
#define IP_MIN_HEADER_SIZE 20
#define IP_MAX_HEADER_SIZE 60
#define HOSTNAME_SIZE 256
#define SEQUENCE_COUNT 65536
#define EXIT_USAGE 64 /* inetutils exits with EX_USAGE on a usage error */

#define ICMP_TYPE_ECHO_REPLY 0
#define ICMP_TYPE_DEST_UNREACH 3
#define ICMP_TYPE_SOURCE_QUENCH 4
#define ICMP_TYPE_REDIRECT 5
#define ICMP_TYPE_ECHO_REQUEST 8
#define ICMP_TYPE_TIME_EXCEEDED 11
#define ICMP_TYPE_PARAM_PROBLEM 12
#define ICMP_TYPE_TIMESTAMP 13
#define ICMP_TYPE_ADDRESS 17

extern volatile sig_atomic_t g_stop; /* set by SIGINT */
extern volatile sig_atomic_t g_tick; /* set by SIGALRM, once per second */

/* Echo request as sent: multi-byte fields are in network byte order */
typedef struct icmp_s {
	uint8_t type;
	uint8_t code;
	uint16_t checksum;
	uint16_t identifier;
	uint16_t sequence;
	uint8_t payload[PAYLOAD_SIZE];
} icmp_t;

typedef struct received_s {
	uint8_t buffer[BUFFER_SIZE];
	size_t length;
	struct in_addr from;
} received_t;

typedef enum packet_kind_e {
	PACKET_IGNORED = 0,
	PACKET_TOO_SHORT,
	PACKET_ECHO_REPLY,
	PACKET_ICMP_ERROR
} packet_kind_t;

/* Result of classify_packet; the pointers point into the received buffer */
typedef struct packet_s {
	packet_kind_t kind;
	const uint8_t *icmp;
	size_t icmp_len;			/* ICMP header + data, the "N bytes" printed */
	uint8_t ttl;
	uint8_t type;
	uint8_t code;
	uint16_t sequence;			/* host order; for an error, the quoted request's */
	bool checksum_ok;
	const uint8_t *quoted_ip;	/* PACKET_ICMP_ERROR only, NULL otherwise */
	size_t quoted_len;			/* bytes from quoted_ip to the end of the packet */
} packet_t;

typedef struct rtt_s {
	bool valid;
	double ms;
} rtt_t;

typedef struct stats_s {
	size_t transmitted;
	size_t received;
	size_t duplicates;
	size_t timed;				/* replies with a usable timestamp */
	double min;
	double max;
	double sum;
	double sum_squared;
	uint8_t seen[SEQUENCE_COUNT / 8];	/* one bit per sequence number */
} stats_t;

typedef struct options_s {
	bool verbose;
	int ttl;
	const char *target;
} options_t;

typedef enum parse_result_e {
	PARSE_OK = 0,
	PARSE_HELP,
	PARSE_ERROR
} parse_result_t;

typedef struct ping_s {
	options_t opts;
	int socket_fd;
	uint16_t ident;
	uint16_t next_sequence;
	struct sockaddr_in dest_addr;
	char dest_ip[INET_ADDRSTRLEN];
	char hostname[HOSTNAME_SIZE];
	sigset_t wait_mask;			/* signal mask used while waiting in pselect */
	stats_t stats;
} ping_t;

#ifdef DEBUG
# define DEBUG_TXT RED "DEBUG" RESET
void debug(const char *func, int line, const char *fmt, ...)
	__attribute__((format(printf, 3, 4)));
void print_bytes(const uint8_t *buf, size_t len);
# define PING_DEBUG(...) debug(__func__, __LINE__, __VA_ARGS__)
# define PING_PRINT_BYTES(buf, len) print_bytes(buf, len)
#else
# define PING_DEBUG(...) ((void)0)
# define PING_PRINT_BYTES(buf, len) ((void)0)
#endif

/* signal.c */
int setup_signals(ping_t *ping);
int start_timer(void);
void deliver_pending_signals(const ping_t *ping);

/* parser.c */
parse_result_t parse_options(int ac, char **av, options_t *opts);
int resolve_target(ping_t *ping);

/* packet.c: pure functions, no I/O */
uint16_t icmp_checksum(const uint8_t *data, size_t len);
icmp_t build_echo_request(uint16_t ident, uint16_t sequence,
						  struct timespec sent_at);
packet_t classify_packet(const uint8_t *buf, size_t len, uint16_t ident,
						 struct in_addr dest);
rtt_t compute_rtt(const packet_t *reply, struct timespec now);

/* stats.c */
void stats_init(stats_t *stats);
void stats_record_sent(stats_t *stats, uint16_t sequence);
bool stats_is_duplicate(const stats_t *stats, uint16_t sequence);
void stats_record_reply(stats_t *stats, uint16_t sequence);
void stats_record_rtt(stats_t *stats, double rtt_ms);
int stats_loss_percent(const stats_t *stats);
double stats_average(const stats_t *stats);
double stats_stddev(const stats_t *stats);

/* datagram.c */
int open_socket(ping_t *ping);
void close_socket(ping_t *ping);
int send_echo_request(ping_t *ping);
int wait_for_packet(const ping_t *ping);
int receive_packet(const ping_t *ping, received_t *rx);

/* utils.c */
void print_ping_header(const ping_t *ping);
void print_echo_reply(const packet_t *reply, struct in_addr from, rtt_t rtt,
					  bool duplicate);
void print_icmp_error(const packet_t *error, struct in_addr from, bool verbose);
void print_packet_too_short(size_t len, struct in_addr from);
void print_checksum_mismatch(struct in_addr from);
void print_statistics(const ping_t *ping);
void print_help(const char *program_name);
void print_usage_hint(const char *program_name);
void print_error(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
