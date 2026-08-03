#include <stdio.h>
#include <stdbool.h>

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#define RELAY_PIN 22

#define RELAY_OFF_LEVEL 0
#define RELAY_ON_LEVEL  1

#define WATCHDOG_TIMEOUT_MS 2000
#define HEALTHY_RUN_SECONDS 6

static void relay_off(void) {
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
}

static void relay_on(void) {
    gpio_put(RELAY_PIN, RELAY_ON_LEVEL);
}

int main(void) {
    /*
     * Establish the safe STOP state immediately during boot.
     */
    gpio_init(RELAY_PIN);
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
    gpio_set_dir(RELAY_PIN, GPIO_OUT);
    relay_off();

    /*
     * Check this before enabling the watchdog again.
     */
    bool rebooted_by_watchdog =
        watchdog_caused_reboot();

    stdio_init_all();

    /*
     * Give the USB serial connection time to appear.
     */
    sleep_ms(2000);

    printf("\nStep 8 hardware watchdog test\n");
    printf(
        "Watchdog timeout: %d ms\n",
        WATCHDOG_TIMEOUT_MS
    );
    stdio_flush();

    if (rebooted_by_watchdog) {
        /*
         * Remain permanently in STOP after watchdog recovery.
         */
        relay_off();

        /*
         * Repeat the message so the Serial Monitor can attach
         * after the Pico USB device reconnects.
         */
        while (true) {
            printf("\nWATCHDOG RESET DETECTED\n");
            printf("Relay remains OFF after reboot\n");
            printf("LED must remain OFF\n");
            printf("System is latched in STOP for this test\n");
            stdio_flush();

            sleep_ms(1000);
        }
    }

    printf("Normal startup\n");
    printf("Relay currently OFF\n");
    printf("Test begins in 3 seconds\n");
    stdio_flush();

    sleep_ms(3000);

    /*
     * Enable the Pico's internal hardware watchdog.
     */
    watchdog_enable(
        WATCHDOG_TIMEOUT_MS,
        true
    );

    /*
     * Simulate a healthy CLEAR state.
     */
    relay_on();

    printf("\nCLEAR STATE\n");
    printf("Relay ON, LED should be ON\n");
    printf("Feeding watchdog normally...\n");
    stdio_flush();

    for (
        int second = 1;
        second <= HEALTHY_RUN_SECONDS;
        second++
    ) {
        /*
         * Feed only after the simulated healthy cycle.
         */
        watchdog_update();

        printf(
            "Healthy cycle %d/%d | watchdog fed\n",
            second,
            HEALTHY_RUN_SECONDS
        );
        stdio_flush();

        sleep_ms(1000);
    }

    /*
     * Start one final complete watchdog period.
     */
    watchdog_update();

    printf("\nDELIBERATE MAIN-LOOP HANG NOW\n");
    printf("No more watchdog updates will occur\n");
    printf(
        "LED may remain ON for about %d ms\n",
        WATCHDOG_TIMEOUT_MS
    );
    printf(
        "Then Pico should reset and LED should turn OFF\n"
    );
    stdio_flush();

    /*
     * Deliberately simulate frozen firmware.
     */
    while (true) {
        tight_loop_contents();
    }
}