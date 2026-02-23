/**
 * @file test_ag_time.c
 * @brief Unit tests for the ag_time portable time wrapper.
 */

#include <cmocka.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "ag_time/ag_time.h"

/* =========================================================================
 * Helpers — fake time source for deterministic tests
 * ========================================================================= */

/** A well-known epoch value: 2023-11-14 22:13:20 UTC */
#define FAKE_EPOCH ((time_t)1700000000)

/** A second well-known epoch: 2000-01-01 00:00:00 UTC */
#define Y2K_EPOCH ((time_t)946684800)

static time_t fake_time_source(time_t* timer) {
	time_t val = FAKE_EPOCH;
	if (timer) {
		*timer = val;
	}
	return val;
}

/* =========================================================================
 * Fixtures
 * ========================================================================= */

static int setup(void** state) {
	(void)state;
	/* Reset to defaults before each test */
	ag_time_set_time_source(NULL);
	ag_time_set_hires_source(NULL);
	ag_time_tzset(0);
	return 0;
}

static int teardown(void** state) {
	(void)state;
	ag_time_set_time_source(NULL);
	ag_time_set_hires_source(NULL);
	ag_time_tzset(0);
	return 0;
}

/* =========================================================================
 * ag_time_time — injectable time source
 * ========================================================================= */

static void test_time_default_source(void** state) {
	(void)state;
	/* Without injection, should return a reasonable value (> Y2K). */
	time_t t = ag_time_time(NULL);
	assert_true(t > Y2K_EPOCH);
}

static void test_time_injected_source(void** state) {
	(void)state;
	ag_time_set_time_source(fake_time_source);

	time_t t = ag_time_time(NULL);
	assert_int_equal(t, FAKE_EPOCH);
}

static void test_time_injected_with_output_param(void** state) {
	(void)state;
	ag_time_set_time_source(fake_time_source);

	time_t out = 0;
	time_t ret = ag_time_time(&out);
	assert_int_equal(ret, FAKE_EPOCH);
	assert_int_equal(out, FAKE_EPOCH);
}

static void test_time_restore_default(void** state) {
	(void)state;
	ag_time_set_time_source(fake_time_source);
	assert_int_equal(ag_time_time(NULL), FAKE_EPOCH);

	ag_time_set_time_source(NULL);
	time_t t = ag_time_time(NULL);
	assert_true(t > Y2K_EPOCH); /* system time again */
}

/* =========================================================================
 * ag_time_gmtime — thread-safe UTC conversion
 * ========================================================================= */

static void test_gmtime_null_ptr(void** state) {
	(void)state;
	struct tm result;
	time_t t = FAKE_EPOCH;

	assert_int_equal(ag_time_gmtime(NULL, &result), AG_TIME_ERR_NULL_PTR);
	assert_int_equal(ag_time_gmtime(&t, NULL), AG_TIME_ERR_NULL_PTR);
	assert_int_equal(ag_time_gmtime(NULL, NULL), AG_TIME_ERR_NULL_PTR);
}

static void test_gmtime_known_epoch(void** state) {
	(void)state;
	/* 1700000000 = 2023-11-14 22:13:20 UTC */
	time_t t = FAKE_EPOCH;
	struct tm result;

	ag_time_err_t err = ag_time_gmtime(&t, &result);
	assert_int_equal(err, AG_TIME_OK);

	assert_int_equal(result.tm_year, 2023 - 1900);
	assert_int_equal(result.tm_mon, 11 - 1); /* 0-based */
	assert_int_equal(result.tm_mday, 14);
	assert_int_equal(result.tm_hour, 22);
	assert_int_equal(result.tm_min, 13);
	assert_int_equal(result.tm_sec, 20);
}

static void test_gmtime_unix_epoch(void** state) {
	(void)state;
	time_t t = 0;
	struct tm result;

	ag_time_err_t err = ag_time_gmtime(&t, &result);
	assert_int_equal(err, AG_TIME_OK);

	assert_int_equal(result.tm_year, 1970 - 1900);
	assert_int_equal(result.tm_mon, 0);
	assert_int_equal(result.tm_mday, 1);
	assert_int_equal(result.tm_hour, 0);
	assert_int_equal(result.tm_min, 0);
	assert_int_equal(result.tm_sec, 0);
}

/* =========================================================================
 * ag_time_localtime — UTC + offset
 * ========================================================================= */

static void test_localtime_zero_offset(void** state) {
	(void)state;
	/* With offset 0 -> localtime == gmtime */
	time_t t = FAKE_EPOCH;
	struct tm gm, loc;

	ag_time_gmtime(&t, &gm);
	ag_time_localtime(&t, &loc);

	assert_int_equal(loc.tm_year, gm.tm_year);
	assert_int_equal(loc.tm_mon, gm.tm_mon);
	assert_int_equal(loc.tm_mday, gm.tm_mday);
	assert_int_equal(loc.tm_hour, gm.tm_hour);
	assert_int_equal(loc.tm_min, gm.tm_min);
	assert_int_equal(loc.tm_sec, gm.tm_sec);
}

static void test_localtime_positive_offset(void** state) {
	(void)state;
	/* CET = UTC+1 (3600 s) */
	ag_time_tzset(3600);

	/* FAKE_EPOCH = 2023-11-14 22:13:20 UTC -> 23:13:20 CET */
	time_t t = FAKE_EPOCH;
	struct tm result;

	ag_time_err_t err = ag_time_localtime(&t, &result);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(result.tm_hour, 23);
	assert_int_equal(result.tm_min, 13);
	assert_int_equal(result.tm_sec, 20);
}

static void test_localtime_negative_offset(void** state) {
	(void)state;
	/* EST = UTC-5 (-18000 s) */
	ag_time_tzset(-18000);

	/* FAKE_EPOCH = 2023-11-14 22:13:20 UTC -> 17:13:20 EST */
	time_t t = FAKE_EPOCH;
	struct tm result;

	ag_time_err_t err = ag_time_localtime(&t, &result);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(result.tm_hour, 17);
	assert_int_equal(result.tm_min, 13);
	assert_int_equal(result.tm_sec, 20);
}

static void test_localtime_offset_day_rollover(void** state) {
	(void)state;
	/* UTC+3 on FAKE_EPOCH: 22:13:20 + 3h = 01:13:20 next day (Nov 15) */
	ag_time_tzset(3 * 3600);

	time_t t = FAKE_EPOCH;
	struct tm result;

	ag_time_err_t err = ag_time_localtime(&t, &result);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(result.tm_hour, 1);
	assert_int_equal(result.tm_min, 13);
	assert_int_equal(result.tm_sec, 20);
	assert_int_equal(result.tm_mday, 15);
}

static void test_localtime_null_ptr(void** state) {
	(void)state;
	struct tm result;
	time_t t = FAKE_EPOCH;

	assert_int_equal(ag_time_localtime(NULL, &result), AG_TIME_ERR_NULL_PTR);
	assert_int_equal(ag_time_localtime(&t, NULL), AG_TIME_ERR_NULL_PTR);
}

/* =========================================================================
 * ag_time_mktime_utc — struct tm (UTC) -> time_t
 * ========================================================================= */

static void test_mktime_utc_known_date(void** state) {
	(void)state;
	/* 2023-11-14 22:13:20 UTC = 1700000000 */
	struct tm tm_in = {0};
	tm_in.tm_year = 2023 - 1900;
	tm_in.tm_mon = 11 - 1;
	tm_in.tm_mday = 14;
	tm_in.tm_hour = 22;
	tm_in.tm_min = 13;
	tm_in.tm_sec = 20;

	time_t result;
	ag_time_err_t err = ag_time_mktime_utc(&tm_in, &result);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(result, FAKE_EPOCH);
}

static void test_mktime_utc_unix_epoch(void** state) {
	(void)state;
	struct tm tm_in = {0};
	tm_in.tm_year = 1970 - 1900;
	tm_in.tm_mon = 0;
	tm_in.tm_mday = 1;

	time_t result;
	ag_time_err_t err = ag_time_mktime_utc(&tm_in, &result);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(result, 0);
}

static void test_mktime_utc_y2k(void** state) {
	(void)state;
	struct tm tm_in = {0};
	tm_in.tm_year = 2000 - 1900;
	tm_in.tm_mon = 0;
	tm_in.tm_mday = 1;

	time_t result;
	ag_time_err_t err = ag_time_mktime_utc(&tm_in, &result);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(result, Y2K_EPOCH);
}

static void test_mktime_utc_leap_year(void** state) {
	(void)state;
	/* 2024-02-29 00:00:00 UTC (2024 is a leap year) */
	struct tm tm_in = {0};
	tm_in.tm_year = 2024 - 1900;
	tm_in.tm_mon = 1; /* February */
	tm_in.tm_mday = 29;

	time_t result;
	ag_time_err_t err = ag_time_mktime_utc(&tm_in, &result);
	assert_int_equal(err, AG_TIME_OK);

	/* Verify round-trip: time_t -> gmtime -> same date */
	struct tm check;
	ag_time_gmtime(&result, &check);
	assert_int_equal(check.tm_year, 2024 - 1900);
	assert_int_equal(check.tm_mon, 1);
	assert_int_equal(check.tm_mday, 29);
}

static void test_mktime_utc_null_ptr(void** state) {
	(void)state;
	struct tm tm_in = {0};
	time_t result;

	assert_int_equal(ag_time_mktime_utc(NULL, &result), AG_TIME_ERR_NULL_PTR);
	assert_int_equal(ag_time_mktime_utc(&tm_in, NULL), AG_TIME_ERR_NULL_PTR);
}

/* =========================================================================
 * ag_time_gmtime <-> ag_time_mktime_utc round-trip
 * ========================================================================= */

static void test_roundtrip_gmtime_mktime_utc(void** state) {
	(void)state;
	time_t original = FAKE_EPOCH;
	struct tm broken;
	time_t reconstructed;

	ag_time_err_t err = ag_time_gmtime(&original, &broken);
	assert_int_equal(err, AG_TIME_OK);

	err = ag_time_mktime_utc(&broken, &reconstructed);
	assert_int_equal(err, AG_TIME_OK);

	assert_int_equal(reconstructed, original);
}

/* =========================================================================
 * ag_time_difftime — thin wrapper
 * ========================================================================= */

static void test_difftime_basic(void** state) {
	(void)state;
	time_t t1 = 1000;
	time_t t0 = 500;

	double diff = ag_time_difftime(t1, t0);
	assert_true(diff > 499.0 && diff < 501.0);
}

/* =========================================================================
 * ag_time_strftime — thin wrapper
 * ========================================================================= */

static void test_strftime_iso(void** state) {
	(void)state;
	time_t t = FAKE_EPOCH;
	struct tm broken;
	ag_time_gmtime(&t, &broken);

	char buf[64];
	size_t n = ag_time_strftime(buf, sizeof(buf), "%Y-%m-%d", &broken);
	assert_true(n > 0);
	assert_string_equal(buf, "2023-11-14");
}

/* =========================================================================
 * ag_time_strptime — parsing
 * ========================================================================= */

static void test_strptime_null_ptr(void** state) {
	(void)state;
	struct tm out;
	uint32_t ns;
	assert_int_equal(ag_time_strptime(NULL, "%Y", &out, &ns), AG_TIME_ERR_NULL_PTR);
	assert_int_equal(ag_time_strptime("x", NULL, &out, &ns), AG_TIME_ERR_NULL_PTR);
	assert_int_equal(ag_time_strptime("x", "%Y", NULL, &ns), AG_TIME_ERR_NULL_PTR);
}

/* User's primary format: DD/MM/YYYY - HH:MM:SS.cc */
static void test_strptime_full_format(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));
	uint32_t ns = 0;

	ag_time_err_t err = ag_time_strptime("22/02/2026 - 14:30:45.12", "%d/%m/%Y - %H:%M:%S.%f", &out, &ns);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(out.tm_mday, 22);
	assert_int_equal(out.tm_mon, 1);	/* February = 1 */
	assert_int_equal(out.tm_year, 126); /* 2026 - 1900 */
	assert_int_equal(out.tm_hour, 14);
	assert_int_equal(out.tm_min, 30);
	assert_int_equal(out.tm_sec, 45);
	assert_int_equal(ns, 120000000u); /* .12 = 120 ms = 120000000 ns */
}

static void test_strptime_iso_date(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));

	ag_time_err_t err = ag_time_strptime("2026-02-22", "%Y-%m-%d", &out, NULL);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(out.tm_year, 126);
	assert_int_equal(out.tm_mon, 1);
	assert_int_equal(out.tm_mday, 22);
}

static void test_strptime_time_only(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));

	ag_time_err_t err = ag_time_strptime("23:59:60", "%H:%M:%S", &out, NULL);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(out.tm_hour, 23);
	assert_int_equal(out.tm_min, 59);
	assert_int_equal(out.tm_sec, 60); /* leap second */
}

static void test_strptime_frac_3_digits(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));
	uint32_t ns = 0;

	/* 3 digits = milliseconds */
	ag_time_err_t err = ag_time_strptime("10:20:30.456", "%H:%M:%S.%f", &out, &ns);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(out.tm_sec, 30);
	assert_int_equal(ns, 456000000u); /* 456 ms */
}

static void test_strptime_frac_9_digits(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));
	uint32_t ns = 0;

	ag_time_err_t err = ag_time_strptime("00:00:00.123456789", "%H:%M:%S.%f", &out, &ns);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(ns, 123456789u);
}

static void test_strptime_no_frac_null_subsec(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));

	/* subsec_ns = NULL, no %f in format — should succeed */
	ag_time_err_t err = ag_time_strptime("01/01/2000", "%d/%m/%Y", &out, NULL);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(out.tm_mday, 1);
	assert_int_equal(out.tm_mon, 0);
	assert_int_equal(out.tm_year, 100);
}

static void test_strptime_invalid_input(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));

	/* Month 13 is invalid */
	assert_int_equal(ag_time_strptime("01/13/2026", "%d/%m/%Y", &out, NULL), AG_TIME_ERR_INVALID);

	/* Literal mismatch: expected '/' got '-' */
	assert_int_equal(ag_time_strptime("01-02-2026", "%d/%m/%Y", &out, NULL), AG_TIME_ERR_INVALID);

	/* Non-digit where digit expected */
	assert_int_equal(ag_time_strptime("AB/02/2026", "%d/%m/%Y", &out, NULL), AG_TIME_ERR_INVALID);

	/* Trailing garbage after valid parse */
	assert_int_equal(ag_time_strptime("01/02/2026 EXTRA", "%d/%m/%Y", &out, NULL), AG_TIME_ERR_INVALID);
}

static void test_strptime_literal_percent(void** state) {
	(void)state;
	struct tm out;
	memset(&out, 0, sizeof(out));

	ag_time_err_t err = ag_time_strptime("2026%02", "%Y%%%m", &out, NULL);

	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(out.tm_year, 126);
	assert_int_equal(out.tm_mon, 1);
}

/* =========================================================================
 * ag_time_clock_gettime — high-resolution time
 * ========================================================================= */

/** Fake hires source: returns FAKE_EPOCH + 500ms */
static int fake_hires_source(ag_time_timespec_t* tp) {
	tp->tv_sec = FAKE_EPOCH;
	tp->tv_nsec = 500000000u; /* 500 ms */
	return 0;
}

/** Failing hires source */
static int failing_hires_source(ag_time_timespec_t* tp) {
	(void)tp;
	return -1;
}

static void test_gettime_null_ptr(void** state) {
	(void)state;
	assert_int_equal(ag_time_clock_gettime(NULL), AG_TIME_ERR_NULL_PTR);
}

static void test_gettime_platform_default(void** state) {
	(void)state;
	/* Without injection, should return a reasonable time (> Y2K). */
	ag_time_timespec_t tp;
	ag_time_err_t err = ag_time_clock_gettime(&tp);
	assert_int_equal(err, AG_TIME_OK);
	assert_true(tp.tv_sec > Y2K_EPOCH);
	assert_true(tp.tv_nsec < 1000000000u); /* must be < 1 second */
}

static void test_gettime_injected_hires(void** state) {
	(void)state;
	ag_time_set_hires_source(fake_hires_source);

	ag_time_timespec_t tp;
	ag_time_err_t err = ag_time_clock_gettime(&tp);
	assert_int_equal(err, AG_TIME_OK);
	assert_int_equal(tp.tv_sec, FAKE_EPOCH);
	assert_int_equal(tp.tv_nsec, 500000000u);
}

static void test_gettime_injected_hires_fails(void** state) {
	(void)state;
	ag_time_set_hires_source(failing_hires_source);

	ag_time_timespec_t tp;
	ag_time_err_t err = ag_time_clock_gettime(&tp);
	assert_int_equal(err, AG_TIME_ERR_INVALID);
}

static void test_gettime_restore_default(void** state) {
	(void)state;
	ag_time_set_hires_source(fake_hires_source);
	{
		ag_time_timespec_t tp;
		ag_time_clock_gettime(&tp);
		assert_int_equal(tp.tv_sec, FAKE_EPOCH);
	}

	/* Restore platform default */
	ag_time_set_hires_source(NULL);
	{
		ag_time_timespec_t tp;
		ag_time_err_t err = ag_time_clock_gettime(&tp);
		assert_int_equal(err, AG_TIME_OK);
		assert_true(tp.tv_sec > Y2K_EPOCH);
	}
}

/* =========================================================================
 * ag_time_to_ms / ag_time_to_us — inline helpers
 * ========================================================================= */

static void test_to_ms(void** state) {
	(void)state;
	ag_time_timespec_t tp;
	tp.tv_sec = 100;
	tp.tv_nsec = 500000000u; /* 0.5 s */

	uint64_t ms = ag_time_to_ms(&tp);
	assert_int_equal(ms, 100500ULL); /* 100*1000 + 500 */
}

static void test_to_us(void** state) {
	(void)state;
	ag_time_timespec_t tp;
	tp.tv_sec = 10;
	tp.tv_nsec = 123456000u; /* 123.456 ms */

	uint64_t us = ag_time_to_us(&tp);
	assert_int_equal(us, 10123456ULL); /* 10*1000000 + 123456 */
}

/* =========================================================================
 * Test runner
 * ========================================================================= */

int main(void) {
	/* Print library configuration before running tests */
	ag_time_print_config();

	const struct CMUnitTest tests[] = {
		/* ag_time_time */
		cmocka_unit_test_setup_teardown(test_time_default_source, setup, teardown),
		cmocka_unit_test_setup_teardown(test_time_injected_source, setup, teardown),
		cmocka_unit_test_setup_teardown(test_time_injected_with_output_param, setup, teardown),
		cmocka_unit_test_setup_teardown(test_time_restore_default, setup, teardown),

		/* ag_time_gmtime */
		cmocka_unit_test_setup_teardown(test_gmtime_null_ptr, setup, teardown),
		cmocka_unit_test_setup_teardown(test_gmtime_known_epoch, setup, teardown),
		cmocka_unit_test_setup_teardown(test_gmtime_unix_epoch, setup, teardown),

		/* ag_time_localtime */
		cmocka_unit_test_setup_teardown(test_localtime_zero_offset, setup, teardown),
		cmocka_unit_test_setup_teardown(test_localtime_positive_offset, setup, teardown),
		cmocka_unit_test_setup_teardown(test_localtime_negative_offset, setup, teardown),
		cmocka_unit_test_setup_teardown(test_localtime_offset_day_rollover, setup, teardown),
		cmocka_unit_test_setup_teardown(test_localtime_null_ptr, setup, teardown),

		/* ag_time_mktime_utc */
		cmocka_unit_test_setup_teardown(test_mktime_utc_known_date, setup, teardown),
		cmocka_unit_test_setup_teardown(test_mktime_utc_unix_epoch, setup, teardown),
		cmocka_unit_test_setup_teardown(test_mktime_utc_y2k, setup, teardown),
		cmocka_unit_test_setup_teardown(test_mktime_utc_leap_year, setup, teardown),
		cmocka_unit_test_setup_teardown(test_mktime_utc_null_ptr, setup, teardown),

		/* round-trip */
		cmocka_unit_test_setup_teardown(test_roundtrip_gmtime_mktime_utc, setup, teardown),

		/* thin wrappers */
		cmocka_unit_test_setup_teardown(test_difftime_basic, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strftime_iso, setup, teardown),

		/* ag_time_strptime */
		cmocka_unit_test_setup_teardown(test_strptime_null_ptr, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_full_format, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_iso_date, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_time_only, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_frac_3_digits, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_frac_9_digits, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_no_frac_null_subsec, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_invalid_input, setup, teardown),
		cmocka_unit_test_setup_teardown(test_strptime_literal_percent, setup, teardown),

		/* ag_time_clock_gettime */
		cmocka_unit_test_setup_teardown(test_gettime_null_ptr, setup, teardown),
		cmocka_unit_test_setup_teardown(test_gettime_platform_default, setup, teardown),
		cmocka_unit_test_setup_teardown(test_gettime_injected_hires, setup, teardown),
		cmocka_unit_test_setup_teardown(test_gettime_injected_hires_fails, setup, teardown),
		cmocka_unit_test_setup_teardown(test_gettime_restore_default, setup, teardown),

		/* inline helpers */
		cmocka_unit_test_setup_teardown(test_to_ms, setup, teardown),
		cmocka_unit_test_setup_teardown(test_to_us, setup, teardown),
	};

	return cmocka_run_group_tests(tests, NULL, NULL);
}
