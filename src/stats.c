#include "ft_ping.h"
#include <float.h>
#include <math.h>
#include <string.h>

void stats_init(stats_t *stats) {
	memset(stats, 0, sizeof *stats);
	stats->min = DBL_MAX;
	stats->max = 0;
}

void stats_record_sent(stats_t *stats, uint16_t sequence) {
	stats->seen[sequence / 8] &= (uint8_t)~(1u << (sequence % 8));
	stats->transmitted++;
}

bool stats_is_duplicate(const stats_t *stats, uint16_t sequence) {
	return (stats->seen[sequence / 8] >> (sequence % 8)) & 1;
}

void stats_record_reply(stats_t *stats, uint16_t sequence) {
	if (stats_is_duplicate(stats, sequence)) {
		stats->duplicates++;
		return;
	}
	stats->seen[sequence / 8] |= (uint8_t)(1u << (sequence % 8));
	stats->received++;
}

void stats_record_rtt(stats_t *stats, double rtt_ms) {
	stats->timed++;
	stats->sum += rtt_ms;
	stats->sum_squared += rtt_ms * rtt_ms;
	if (rtt_ms < stats->min)
		stats->min = rtt_ms;
	if (rtt_ms > stats->max)
		stats->max = rtt_ms;
}

int stats_loss_percent(const stats_t *stats) {
	if (stats->transmitted == 0 || stats->received >= stats->transmitted)
		return 0;
	return (int)(((stats->transmitted - stats->received) * 100)
		/ stats->transmitted);
}

double stats_average(const stats_t *stats) {
	if (stats->timed == 0)
		return 0.0;
	return stats->sum / (double)stats->timed;
}

double stats_stddev(const stats_t *stats) {
	double avg;
	double variance;

	if (stats->timed == 0)
		return 0.0;
	avg = stats_average(stats);
	variance = stats->sum_squared / (double)stats->timed - avg * avg;
	return sqrt(variance < 0 ? 0 : variance);
}
