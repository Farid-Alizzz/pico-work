#include <stdio.h>
#include "pico/stdlib.h"

/*
 * Change only this pin when testing another ultrasonic channel.
 *
 * U1 = GP2
 * U2 = GP4
 * U3 = GP6
 * U4 = GP8
 * U5 = GP10
 * U6 = GP12
 */
#define TRIG_PIN 12

/*
 * Trigger once every 200 ms so the oscilloscope can find
 * the repeating ECHO pulse easily.
 */
#define TRIGGER_INTERVAL_MS 200

int main(void) {
    stdio_init_all();

    gpio_init(TRIG_PIN);
    gpio_set_dir(TRIG_PIN, GPIO_OUT);
    gpio_put(TRIG_PIN, 0);

    sleep_ms(2000);

    unsigned int trigger_number = 1;

    while (true) {
        /*
         * JSN-SR04T trigger pulse:
         * LOW briefly, HIGH for 10 us, then LOW.
         */
        gpio_put(TRIG_PIN, 0);
        sleep_us(2);

        gpio_put(TRIG_PIN, 1);
        sleep_us(10);
        gpio_put(TRIG_PIN, 0);

        printf("Trigger %u sent on GP%d\n", trigger_number, TRIG_PIN);
        stdio_flush();

        trigger_number++;
        sleep_ms(TRIGGER_INTERVAL_MS);
    }
}