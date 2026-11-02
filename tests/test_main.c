#include "test.h"

int g_checks = 0;
int g_failures = 0;

int main(void) {
	run_packet_tests();
	run_stats_tests();
	run_output_tests();
	printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
