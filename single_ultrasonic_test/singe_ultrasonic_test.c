#include <stdio.h>
#include "pico/stdlib.h"

#define TRIG_PIN 12
#define ECHO_PIN 13

#define ECHO_TIMEOUT_US 30000
#define MEASUREMENT_INTERVAL_MS 200

int main(void) {
    stdio_init_all();

    gpio_init(TRIG_PIN);
    gpio_set_dir(TRIG_PIN, GPIO_OUT);
    gpio_put(TRIG_PIN, 0);

    gpio_init(ECHO_PIN);
    gpio_set_dir(ECHO_PIN, GPIO_IN);
    gpio_pull_down(ECHO_PIN);

    sleep_ms(2000);

    unsigned int measurement_number = 1;

    while (true) {
        printf("\nMeasurement %u starting\n", measurement_number);
        stdio_flush();

        /* Send one 10-microsecond trigger pulse. */
        gpio_put(TRIG_PIN, 0);
        sleep_us(2);

        gpio_put(TRIG_PIN, 1);
        sleep_us(10);
        gpio_put(TRIG_PIN, 0);

        /* Wait for ECHO to go high, with a timeout. */
        uint64_t wait_start_us = time_us_64();

        while (!gpio_get(ECHO_PIN)) {
            if ((time_us_64() - wait_start_us) >= ECHO_TIMEOUT_US) {
                break;
            }
            tight_loop_contents();
        }

        if (!gpio_get(ECHO_PIN)) {
            printf("No echo detected\n");
            stdio_flush();
        } else {
            /* ECHO rose. Measure how long it remains high. */
            uint64_t echo_start_us = time_us_64();

            while (gpio_get(ECHO_PIN)) {
                if ((time_us_64() - echo_start_us) >= ECHO_TIMEOUT_US) {
                    break;
                }
                tight_loop_contents();
            }

            uint64_t pulse_us = time_us_64() - echo_start_us;

            if (gpio_get(ECHO_PIN)) {
                printf("Error: ECHO stayed high too long\n");
            } else {
                /*
                 * Integer distance calculation:
                 * distance_mm ≈ pulse_us × 0.1715
                 */
                uint64_t distance_mm = (pulse_us * 343) / 2000;

                printf(
                    "Pulse: %llu us | Distance: %llu mm\n",
                    pulse_us,
                    distance_mm
                );
            }

            stdio_flush();
        }

        measurement_number++;
        sleep_ms(MEASUREMENT_INTERVAL_MS);
    }
}