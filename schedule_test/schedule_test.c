#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"

#define U1_TRIG_PIN 2
#define U1_ECHO_PIN 3

#define U2_TRIG_PIN 4
#define U2_ECHO_PIN 5

#define U3_TRIG_PIN 6
#define U3_ECHO_PIN 7

#define U4_TRIG_PIN 8
#define U4_ECHO_PIN 9

#define U5_TRIG_PIN 10
#define U5_ECHO_PIN 11

#define U6_TRIG_PIN 12
#define U6_ECHO_PIN 13

/*
 * Guide-aligned listening window.
 * Approximately 102.9 cm maximum theoretical pulse distance.
 */
#define ECHO_WINDOW_US 6000

/*
 * Temporary diagnostic delay.
 * This is intentionally much slower than the final schedule
 * so we can check whether the audible buzzing stops.
 */
#define QUIET_GAP_US 1500

/*
 * Print every completed Group A + Group B cycle.
 */
#define PRINT_EVERY_N_CYCLES 1

typedef enum {
    SENSOR_VALID,
    SENSOR_TIMEOUT,
    SENSOR_OVER_RANGE,
    SENSOR_PRE_HIGH
} sensor_status_t;

typedef struct {
    sensor_status_t status;
    uint32_t pulse_us;
    uint32_t distance_mm;
} measurement_t;

typedef struct {
    bool rose;
    bool fell;
    uint64_t rise_time_us;
    uint64_t fall_time_us;
} capture_t;

void initialize_sensor(uint trig_pin, uint echo_pin) {
    gpio_init(trig_pin);
    gpio_set_dir(trig_pin, GPIO_OUT);
    gpio_put(trig_pin, 0);

    gpio_init(echo_pin);
    gpio_set_dir(echo_pin, GPIO_IN);
    gpio_pull_down(echo_pin);
}

void initialize_all_sensors(void) {
    initialize_sensor(U1_TRIG_PIN, U1_ECHO_PIN);
    initialize_sensor(U2_TRIG_PIN, U2_ECHO_PIN);
    initialize_sensor(U3_TRIG_PIN, U3_ECHO_PIN);
    initialize_sensor(U4_TRIG_PIN, U4_ECHO_PIN);
    initialize_sensor(U5_TRIG_PIN, U5_ECHO_PIN);
    initialize_sensor(U6_TRIG_PIN, U6_ECHO_PIN);
}

void measure_three_sensor_group(
    uint trig_a,
    uint echo_a,
    uint trig_b,
    uint echo_b,
    uint trig_c,
    uint echo_c,
    measurement_t *result_a,
    measurement_t *result_b,
    measurement_t *result_c
) {
    uint echo_pins[3] = {
        echo_a,
        echo_b,
        echo_c
    };

    measurement_t *results[3] = {
        result_a,
        result_b,
        result_c
    };

    capture_t captures[3] = {0};

    uint32_t trigger_mask =
        (1u << trig_a) |
        (1u << trig_b) |
        (1u << trig_c);

    for (int i = 0; i < 3; i++) {
        results[i]->status = SENSOR_TIMEOUT;
        results[i]->pulse_us = 0;
        results[i]->distance_mm = 0;

        /*
         * ECHO should normally be LOW before a trigger.
         */
        if (gpio_get(echo_pins[i])) {
            results[i]->status = SENSOR_PRE_HIGH;
        }
    }

    /*
     * Send the same 10 us trigger pulse to all three sensors
     * in this group.
     */
    gpio_put_masked(trigger_mask, 0);
    sleep_us(2);

    gpio_put_masked(trigger_mask, trigger_mask);
    sleep_us(10);

    gpio_put_masked(trigger_mask, 0);

    uint64_t window_start_us = time_us_64();

    /*
     * Watch all three ECHO pins together during the 6 ms window.
     */
    while ((time_us_64() - window_start_us) < ECHO_WINDOW_US) {
        uint64_t now_us = time_us_64();

        for (int i = 0; i < 3; i++) {
            if (results[i]->status == SENSOR_PRE_HIGH) {
                continue;
            }

            bool echo_level = gpio_get(echo_pins[i]);

            if (!captures[i].rose && echo_level) {
                captures[i].rose = true;
                captures[i].rise_time_us = now_us;
            }

            if (
                captures[i].rose &&
                !captures[i].fell &&
                !echo_level
            ) {
                captures[i].fell = true;
                captures[i].fall_time_us = now_us;

                results[i]->pulse_us =
                    (uint32_t)(
                        captures[i].fall_time_us -
                        captures[i].rise_time_us
                    );

                results[i]->distance_mm =
                    (uint32_t)(
                        ((uint64_t)results[i]->pulse_us * 343ULL) /
                        2000ULL
                    );

                results[i]->status = SENSOR_VALID;
            }
        }

        tight_loop_contents();
    }

    /*
     * Classify channels that did not complete within the window.
     */
    for (int i = 0; i < 3; i++) {
        if (results[i]->status == SENSOR_PRE_HIGH) {
            continue;
        }

        if (!captures[i].rose) {
            results[i]->status = SENSOR_TIMEOUT;
        } else if (!captures[i].fell) {
            results[i]->status = SENSOR_OVER_RANGE;
            results[i]->pulse_us = ECHO_WINDOW_US;
        }
    }
}

void print_result(
    const char *sensor_name,
    measurement_t result
) {
    if (result.status == SENSOR_VALID) {
        uint32_t whole_cm = result.distance_mm / 10;
        uint32_t decimal_mm = result.distance_mm % 10;

        printf(
            "%s=%lu.%lu cm",
            sensor_name,
            (unsigned long)whole_cm,
            (unsigned long)decimal_mm
        );
    } else if (result.status == SENSOR_TIMEOUT) {
        printf("%s=TIMEOUT", sensor_name);
    } else if (result.status == SENSOR_OVER_RANGE) {
        printf("%s=OVER_RANGE", sensor_name);
    } else if (result.status == SENSOR_PRE_HIGH) {
        printf("%s=PRE_HIGH", sensor_name);
    } else {
        printf("%s=INVALID", sensor_name);
    }
}

void print_cycle(
    unsigned long cycle_number,
    measurement_t u1,
    measurement_t u2,
    measurement_t u3,
    measurement_t u4,
    measurement_t u5,
    measurement_t u6
) {
    printf("\nCycle %lu\n", cycle_number);

    printf("  Group A | ");
    print_result("U1", u1);
    printf(" | ");
    print_result("U3", u3);
    printf(" | ");
    print_result("U5", u5);
    printf("\n");

    printf("  Group B | ");
    print_result("U2", u2);
    printf(" | ");
    print_result("U4", u4);
    printf(" | ");
    print_result("U6", u6);
    printf("\n");

    stdio_flush();
}

int main(void) {
    stdio_init_all();

    initialize_all_sensors();

    sleep_ms(2000);

    printf("\nSix-sensor grouped firing test\n");
    printf("Group A: U1, U3, U5\n");
    printf("Group B: U2, U4, U6\n");
    printf("Listening window: %u us\n", ECHO_WINDOW_US);
    printf("Temporary quiet gap: %u us\n\n", QUIET_GAP_US);
    stdio_flush();

    unsigned long cycle_number = 1;

    while (true) {
        measurement_t u1;
        measurement_t u2;
        measurement_t u3;
        measurement_t u4;
        measurement_t u5;
        measurement_t u6;

        /*
         * Group A fires first.
         */
        measure_three_sensor_group(
            U1_TRIG_PIN,
            U1_ECHO_PIN,
            U3_TRIG_PIN,
            U3_ECHO_PIN,
            U5_TRIG_PIN,
            U5_ECHO_PIN,
            &u1,
            &u3,
            &u5
        );

        sleep_us(QUIET_GAP_US);

        /*
         * Group B fires second.
         */
        measure_three_sensor_group(
            U2_TRIG_PIN,
            U2_ECHO_PIN,
            U4_TRIG_PIN,
            U4_ECHO_PIN,
            U6_TRIG_PIN,
            U6_ECHO_PIN,
            &u2,
            &u4,
            &u6
        );

        sleep_us(QUIET_GAP_US);

        if ((cycle_number % PRINT_EVERY_N_CYCLES) == 0) {
            print_cycle(
                cycle_number,
                u1,
                u2,
                u3,
                u4,
                u5,
                u6
            );
        }

        cycle_number++;
    }
}