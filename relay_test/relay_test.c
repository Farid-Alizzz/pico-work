#include <stdio.h>
#include <stdbool.h>

#include "pico/stdlib.h"

#define RELAY_PIN 22

#define RELAY_OFF_LEVEL 0
#define RELAY_ON_LEVEL  1

#define STATE_TIME_MS 3000

static void relay_off(void) {
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
}

static void relay_on(void) {
    gpio_put(RELAY_PIN, RELAY_ON_LEVEL);
}

int main(void) {
    stdio_init_all();

    /*
     * Important startup sequence:
     *
     * Prepare the output latch as LOW before enabling GP22
     * as an output. This helps prevent a brief relay-on pulse
     * during initialization.
     */
    gpio_init(RELAY_PIN);
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
    gpio_set_dir(RELAY_PIN, GPIO_OUT);

    /*
     * Keep relay safely off during the USB serial startup delay.
     */
    relay_off();
    sleep_ms(2000);

    printf("\nStep 7 relay and LED test\n");
    printf("Relay type: active-high\n");
    printf("GP22 LOW  = relay off  = LED off\n");
    printf("GP22 HIGH = relay on   = LED on\n");
    printf("Each state lasts 3 seconds\n\n");
    stdio_flush();

    while (true) {
        /*
         * STOP state:
         * relay de-energized
         * COM and NO disconnected
         * LED should be off
         */
        relay_off();

        printf(
            "STOP STATE | GP22=LOW | RELAY=OFF | LED expected OFF\n"
        );
        stdio_flush();

        sleep_ms(STATE_TIME_MS);

        /*
         * CLEAR state:
         * relay energized
         * COM and NO connected
         * LED should be on
         */
        relay_on();

        printf(
            "CLEAR STATE | GP22=HIGH | RELAY=ON | LED expected ON\n"
        );
        stdio_flush();

        sleep_ms(STATE_TIME_MS);
    }
}