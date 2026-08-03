#include <stdio.h>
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

#define ECHO_TIMEOUT_US 6000
#define BETWEEN_SENSORS_MS 100
#define MEASUREMENT_INTERVAL_MS 1000

typedef struct {
    bool valid;
    bool echo_never_started;
    bool over_range;
    uint64_t pulse_us;
    uint64_t distance_mm;
} measurement_t;

void initialize_sensor(uint trig_pin, uint echo_pin) {
    gpio_init(trig_pin);
    gpio_set_dir(trig_pin, GPIO_OUT);
    gpio_put(trig_pin, 0);

    gpio_init(echo_pin);
    gpio_set_dir(echo_pin, GPIO_IN);
    gpio_pull_down(echo_pin);
}

measurement_t measure_sensor(uint trig_pin, uint echo_pin) {
    measurement_t result = {
        .valid = false,
        .echo_never_started = false,
        .over_range = false,
        .pulse_us = 0,
        .distance_mm = 0
    };

    gpio_put(trig_pin, 0);
    sleep_us(2);

    gpio_put(trig_pin, 1);
    sleep_us(10);
    gpio_put(trig_pin, 0);

    uint64_t wait_start_us = time_us_64();

    while (!gpio_get(echo_pin)) {
        if ((time_us_64() - wait_start_us) >= ECHO_TIMEOUT_US) {
            result.echo_never_started = true;
            return result;
        }

        tight_loop_contents();
    }

    uint64_t echo_start_us = time_us_64();

    while (gpio_get(echo_pin)) {
        if ((time_us_64() - echo_start_us) >= ECHO_TIMEOUT_US) {
            result.over_range = true;
            result.pulse_us = ECHO_TIMEOUT_US;
            return result;
        }

        tight_loop_contents();
    }

    result.pulse_us = time_us_64() - echo_start_us;
    result.distance_mm = (result.pulse_us * 343) / 2000;
    result.valid = true;

    return result;
}

void print_result(const char *name, measurement_t result) {
    if (result.over_range) {
        printf("%s=OVER_RANGE", name);
    } else if (result.echo_never_started) {
        printf("%s=TIMEOUT", name);
    } else if (!result.valid) {
        printf("%s=INVALID", name);
    } else {
        printf("%s=%llu mm", name, result.distance_mm);
    }
}

int main(void) {
    stdio_init_all();

    initialize_sensor(U1_TRIG_PIN, U1_ECHO_PIN);
    initialize_sensor(U2_TRIG_PIN, U2_ECHO_PIN);
    initialize_sensor(U3_TRIG_PIN, U3_ECHO_PIN);
    initialize_sensor(U4_TRIG_PIN, U4_ECHO_PIN);
    initialize_sensor(U5_TRIG_PIN, U5_ECHO_PIN);
    initialize_sensor(U6_TRIG_PIN, U6_ECHO_PIN);

    sleep_ms(2000);

    unsigned int scan_number = 1;

    while (true) {
        measurement_t u1 = measure_sensor(
            U1_TRIG_PIN,
            U1_ECHO_PIN
        );

        sleep_ms(BETWEEN_SENSORS_MS);

        measurement_t u2 = measure_sensor(
            U2_TRIG_PIN,
            U2_ECHO_PIN
        );

        sleep_ms(BETWEEN_SENSORS_MS);

        measurement_t u3 = measure_sensor(
            U3_TRIG_PIN,
            U3_ECHO_PIN
        );

        sleep_ms(BETWEEN_SENSORS_MS);

        measurement_t u4 = measure_sensor(
            U4_TRIG_PIN,
            U4_ECHO_PIN
        );

        sleep_ms(BETWEEN_SENSORS_MS);

        measurement_t u5 = measure_sensor(
            U5_TRIG_PIN,
            U5_ECHO_PIN
        );
        sleep_ms(BETWEEN_SENSORS_MS);

        measurement_t u6 = measure_sensor(
            U6_TRIG_PIN,
            U6_ECHO_PIN
        );

        printf("Scan %u | ", scan_number);

        print_result("U1", u1);
        printf(" | ");

        print_result("U2", u2);
        printf(" | ");

        print_result("U3", u3);
        printf(" | ");

        print_result("U4", u4);
        printf(" | ");

        print_result("U5", u5);
        printf(" | ");

        print_result("U6", u6);
        printf("\n");

        stdio_flush();

        scan_number++;
        sleep_ms(MEASUREMENT_INTERVAL_MS);
    }
}