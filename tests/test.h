#ifndef TEST_H
#define TEST_H

#include <stdio.h>
#include <stdbool.h>
#include "ft_ping.h"

extern int g_checks;
extern int g_failures;

#define CHECK(cond) \
	do { \
		g_checks++; \
		if (!(cond)) { \
			g_failures++; \
			fprintf(stderr, "%s:%d: CHECK failed: %s\n", \
					__FILE__, __LINE__, #cond); \
		} \
	} while (0)

static inline bool near_equal(double a, double b, double epsilon) {
	double diff = a - b;

	if (diff < 0)
		diff = -diff;
	return diff <= epsilon;
}

void run_packet_tests(void);
void run_stats_tests(void);
void run_output_tests(void);

#endif
