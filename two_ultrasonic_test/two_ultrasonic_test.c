#include <stdio.h>
#include "pico/stdlib.h"

#define U1_TRIG_PIN 2
#define U1_ECHO_PIN 3

#define U2_TRIG_PIN 4
#define U2_ECHO_PIN 5

#define ECHO_TIMEOUT_US 30000
#define BETWEEN_SENSORS_MS 100
#define MEASUREMENT_INTERVAL_MS 2000

int main(void) {
    stdio_init_all();

    /* Initialize U1. */
    gpio_init(U1_TRIG_PIN);
    gpio_set_dir(U1_TRIG_PIN, GPIO_OUT);
    gpio_put(U1_TRIG_PIN, 0);

    gpio_init(U1_ECHO_PIN);
    gpio_set_dir(U1_ECHO_PIN, GPIO_IN);
    gpio_pull_down(U1_ECHO_PIN);

    /* Initialize U2. */
    gpio_init(U2_TRIG_PIN);
    gpio_set_dir(U2_TRIG_PIN, GPIO_OUT);
    gpio_put(U2_TRIG_PIN, 0);

    gpio_init(U2_ECHO_PIN);
    gpio_set_dir(U2_ECHO_PIN, GPIO_IN);
    gpio_pull_down(U2_ECHO_PIN);

    sleep_ms(2000);

    unsigned int measurement_number = 1;

    while (true) {
        printf("\nMeasurement %u starting\n", measurement_number);

        /*
         * ----------------
         * Measure U1
         * ----------------
         */

        gpio_put(U1_TRIG_PIN, 0);
        sleep_us(2);

        gpio_put(U1_TRIG_PIN, 1);
        sleep_us(10);
        gpio_put(U1_TRIG_PIN, 0);

        uint64_t u1_wait_start_us = time_us_64();

        while (!gpio_get(U1_ECHO_PIN)) {
            if ((time_us_64() - u1_wait_start_us) >= ECHO_TIMEOUT_US) {
                break;
            }

            tight_loop_contents();
        }

        if (!gpio_get(U1_ECHO_PIN)) {
            printf("U1: No echo detected\n");
        } else {
            uint64_t u1_echo_start_us = time_us_64();

            while (gpio_get(U1_ECHO_PIN)) {
                if ((time_us_64() - u1_echo_start_us) >= ECHO_TIMEOUT_US) {
                    break;
                }

                tight_loop_contents();
            }

            uint64_t u1_pulse_us = time_us_64() - u1_echo_start_us;

            if (gpio_get(U1_ECHO_PIN)) {
                printf("U1: Error - ECHO stayed high too long\n");
            } else {
                uint64_t u1_distance_mm = (u1_pulse_us * 343) / 2000;

                printf(
                    "U1: Pulse: %llu us | Distance: %llu mm\n",
                    u1_pulse_us,
                    u1_distance_mm
                );
            }
        }

        /*
         * Quiet time between sensors to reduce ultrasonic cross-talk.
         */
        sleep_ms(BETWEEN_SENSORS_MS);

        /*
         * ----------------
         * Measure U2
         * ----------------
         */

        gpio_put(U2_TRIG_PIN, 0);
        sleep_us(2);

        gpio_put(U2_TRIG_PIN, 1);
        sleep_us(10);
        gpio_put(U2_TRIG_PIN, 0);

        uint64_t u2_wait_start_us = time_us_64();

        while (!gpio_get(U2_ECHO_PIN)) {
            if ((time_us_64() - u2_wait_start_us) >= ECHO_TIMEOUT_US) {
                break;
            }

            tight_loop_contents();
        }

        if (!gpio_get(U2_ECHO_PIN)) {
            printf("U2: No echo detected\n");
        } else {
            uint64_t u2_echo_start_us = time_us_64();

            while (gpio_get(U2_ECHO_PIN)) {
                if ((time_us_64() - u2_echo_start_us) >= ECHO_TIMEOUT_US) {
                    break;
                }

                tight_loop_contents();
            }

            uint64_t u2_pulse_us = time_us_64() - u2_echo_start_us;

            if (gpio_get(U2_ECHO_PIN)) {
                printf("U2: Error - ECHO stayed high too long\n");
            } else {
                uint64_t u2_distance_mm = (u2_pulse_us * 343) / 2000;

                printf(
                    "U2: Pulse: %llu us | Distance: %llu mm\n",
                    u2_pulse_us,
                    u2_distance_mm
                );
            }
        }

        stdio_flush();

        measurement_number++;
        sleep_ms(MEASUREMENT_INTERVAL_MS);
    }
}