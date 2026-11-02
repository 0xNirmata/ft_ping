#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ft_ping.h"

parse_result_t parse_options(int ac, char **av, options_t *opts) {
	int opt;

	while ((opt = getopt(ac, av, "v?h")) != -1) {
		PING_DEBUG("getopt option '%c' (%d)", opt, opt);
		if (opt == 'v')
			opts->verbose = true;
		else if (opt == 'h')
			return PARSE_HELP;
		else if (optopt == 0 || optopt == '?')
			return PARSE_HELP;
		else
			return PARSE_ERROR;
	}
	if (optind >= ac) {
		print_error("missing host operand");
		return PARSE_ERROR;
	}
	opts->target = av[optind];
	return PARSE_OK;
}

int resolve_target(ping_t *ping) {
	struct addrinfo hints;
	struct addrinfo *res = NULL;
	const char *name;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_flags = AI_CANONNAME;
	if (getaddrinfo(ping->opts.target, NULL, &hints, &res) != 0) {
		print_error("unknown host");
		return -1;
	}
	memcpy(&ping->dest_addr, res->ai_addr, sizeof(ping->dest_addr));
	name = res->ai_canonname != NULL ? res->ai_canonname : ping->opts.target;
	snprintf(ping->hostname, HOSTNAME_SIZE, "%s", name);
	freeaddrinfo(res);
	if (inet_ntop(AF_INET, &ping->dest_addr.sin_addr, ping->dest_ip,
				  sizeof(ping->dest_ip)) == NULL) {
		print_error("%s", strerror(errno));
		return -1;
	}
	return 0;
}
