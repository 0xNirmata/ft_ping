#include "test.h"
#include <math.h>

static void record_rtts(stats_t *s, const double *rtts, size_t count) {
	for (size_t i = 0; i < count; i++)
		stats_record_rtt(s, rtts[i]);
}

static void test_duplicate_false_then_true_after_reply(void) {
	stats_t s;

	stats_init(&s);
	CHECK(!stats_is_duplicate(&s, 7));
	stats_record_reply(&s, 7);
	CHECK(stats_is_duplicate(&s, 7));
	CHECK(!stats_is_duplicate(&s, 8));
}

static void test_second_reply_counts_as_duplicate_not_received(void) {
	stats_t s;

	stats_init(&s);
	stats_record_reply(&s, 3);
	stats_record_reply(&s, 3);
	CHECK(s.received == 1);
	CHECK(s.duplicates == 1);
}

static void test_duplicate_tracking_works_for_sequence_65535(void) {
	stats_t s;

	stats_init(&s);
	CHECK(!stats_is_duplicate(&s, 65535));
	stats_record_reply(&s, 65535);
	CHECK(stats_is_duplicate(&s, 65535));
	CHECK(!stats_is_duplicate(&s, 65534));
}

static void test_sending_a_sequence_again_clears_its_duplicate_bit(void) {
	stats_t s;

	stats_init(&s);
	stats_record_reply(&s, 5);
	stats_record_sent(&s, 5);
	CHECK(!stats_is_duplicate(&s, 5));
	stats_record_reply(&s, 5);
	CHECK(s.received == 2);
	CHECK(s.duplicates == 0);
}

static void test_loss_percent_zero_when_nothing_sent(void) {
	stats_t s;

	stats_init(&s);
	CHECK(stats_loss_percent(&s) == 0);
}

static void test_loss_percent_is_integer_33_for_2_of_3(void) {
	stats_t s;

	stats_init(&s);
	for (int i = 0; i < 3; i++)
		stats_record_sent(&s, (uint16_t)i);
	stats_record_reply(&s, 0);
	stats_record_reply(&s, 1);
	CHECK(stats_loss_percent(&s) == 33);
}

static void test_loss_percent_zero_when_received_reaches_transmitted(void) {
	stats_t s;

	stats_init(&s);
	stats_record_sent(&s, 0);
	stats_record_reply(&s, 0);
	CHECK(stats_loss_percent(&s) == 0);
	stats_record_reply(&s, 1);
	CHECK(stats_loss_percent(&s) == 0);
}

static void test_average_and_stddev_zero_without_timed_replies(void) {
	stats_t s;

	stats_init(&s);
	CHECK(near_equal(stats_average(&s), 0.0, 1e-12));
	CHECK(near_equal(stats_stddev(&s), 0.0, 1e-12));
}

static void test_average_of_1_2_3_is_2(void) {
	stats_t s;
	const double rtts[] = {1.0, 2.0, 3.0};

	stats_init(&s);
	record_rtts(&s, rtts, 3);
	CHECK(s.timed == 3);
	CHECK(near_equal(stats_average(&s), 2.0, 1e-9));
}

static void test_stddev_is_population_not_sample(void) {
	stats_t s;
	const double rtts[] = {1.0, 2.0, 3.0};

	stats_init(&s);
	record_rtts(&s, rtts, 3);
	CHECK(near_equal(stats_stddev(&s), sqrt(2.0 / 3), 1e-9));
}

static void test_min_and_max_follow_recorded_rtts(void) {
	stats_t s;
	const double rtts[] = {2.0, 3.0, 1.0};

	stats_init(&s);
	record_rtts(&s, rtts, 3);
	CHECK(near_equal(s.min, 1.0, 1e-9));
	CHECK(near_equal(s.max, 3.0, 1e-9));
}

void run_stats_tests(void) {
	test_duplicate_false_then_true_after_reply();
	test_second_reply_counts_as_duplicate_not_received();
	test_duplicate_tracking_works_for_sequence_65535();
	test_sending_a_sequence_again_clears_its_duplicate_bit();
	test_loss_percent_zero_when_nothing_sent();
	test_loss_percent_is_integer_33_for_2_of_3();
	test_loss_percent_zero_when_received_reaches_transmitted();
	test_average_and_stddev_zero_without_timed_replies();
	test_average_of_1_2_3_is_2();
	test_stddev_is_population_not_sample();
	test_min_and_max_follow_recorded_rtts();
}
