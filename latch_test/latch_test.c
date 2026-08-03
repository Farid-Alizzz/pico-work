#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"

#define BUMPER_1_PIN 18
#define BUMPER_2_PIN 19
#define BUMPER_3_PIN 20
#define BUMPER_4_PIN 21

#define RELAY_PIN 22
#define RESET_BUTTON_PIN 26

#define RELAY_OFF_LEVEL 0
#define RELAY_ON_LEVEL  1

#define LOOP_INTERVAL_MS 10
#define RESET_DEBOUNCE_MS 30

typedef struct {
    bool stable_pressed;
    bool previous_raw_pressed;
    uint32_t unchanged_time_ms;
} reset_debounce_t;

static void relay_off(void) {
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
}

static void relay_on(void) {
    gpio_put(RELAY_PIN, RELAY_ON_LEVEL);
}

static void initialize_bumper(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

static bool bumper_fault(uint pin) {
    /*
     * NC bumper:
     * LOW  = connected and released
     * HIGH = pressed or disconnected
     */
    return gpio_get(pin);
}

static bool any_bumper_fault(void) {
    return
        bumper_fault(BUMPER_1_PIN) ||
        bumper_fault(BUMPER_2_PIN) ||
        bumper_fault(BUMPER_3_PIN) ||
        bumper_fault(BUMPER_4_PIN);
}

static void initialize_reset_button(void) {
    gpio_init(RESET_BUTTON_PIN);
    gpio_set_dir(RESET_BUTTON_PIN, GPIO_IN);
    gpio_pull_up(RESET_BUTTON_PIN);
}

static bool raw_reset_pressed(void) {
    /*
     * Released = HIGH
     * Pressed  = LOW
     */
    return !gpio_get(RESET_BUTTON_PIN);
}

static bool update_reset_button(
    reset_debounce_t *debounce
) {
    bool raw_pressed = raw_reset_pressed();

    if (raw_pressed == debounce->previous_raw_pressed) {
        if (debounce->unchanged_time_ms < RESET_DEBOUNCE_MS) {
            debounce->unchanged_time_ms += LOOP_INTERVAL_MS;
        }
    } else {
        debounce->previous_raw_pressed = raw_pressed;
        debounce->unchanged_time_ms = 0;
    }

    if (
        debounce->unchanged_time_ms >= RESET_DEBOUNCE_MS &&
        debounce->stable_pressed != raw_pressed
    ) {
        debounce->stable_pressed = raw_pressed;

        /*
         * Return true only on a newly confirmed press.
         * Releasing the button returns false.
         */
        if (debounce->stable_pressed) {
            return true;
        }
    }

    return false;
}

static void print_state(
    bool fault_active,
    bool stop_latched,
    bool reset_pressed
) {
    printf(
        "FAULT=%s | LATCH=%s | RESET=%s | RELAY=%s | LED=%s\n",
        fault_active ? "ACTIVE" : "CLEAR",
        stop_latched ? "STOPPED" : "RELEASED",
        reset_pressed ? "PRESSED" : "RELEASED",
        stop_latched ? "OFF" : "ON",
        stop_latched ? "OFF" : "ON"
    );

    stdio_flush();
}

int main(void) {
    /*
     * Establish STOP immediately at boot.
     */
    gpio_init(RELAY_PIN);
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
    gpio_set_dir(RELAY_PIN, GPIO_OUT);
    relay_off();

    initialize_bumper(BUMPER_1_PIN);
    initialize_bumper(BUMPER_2_PIN);
    initialize_bumper(BUMPER_3_PIN);
    initialize_bumper(BUMPER_4_PIN);

    initialize_reset_button();

    stdio_init_all();
    sleep_ms(2000);

    /*
     * Boot state is intentionally latched STOP.
     * A fresh reset press is required before CLEAR.
     */
    bool stop_latched = true;

    reset_debounce_t reset_button = {
        .stable_pressed = raw_reset_pressed(),
        .previous_raw_pressed = raw_reset_pressed(),
        .unchanged_time_ms = 0
    };

    bool previous_fault = any_bumper_fault();
    bool previous_latch = stop_latched;
    bool previous_reset = reset_button.stable_pressed;

    printf("\nStep 9 stop-latch test\n");
    printf("Boot state is STOP\n");
    printf("Any bumper press or disconnected wire latches STOP\n");
    printf("Removing the fault does not automatically clear STOP\n");
    printf("Reset works only on a fresh press after all faults clear\n\n");

    print_state(
        previous_fault,
        stop_latched,
        reset_button.stable_pressed
    );

    while (true) {
        bool fault_active = any_bumper_fault();

        /*
         * Any active fault immediately sets the latch.
         */
        if (fault_active) {
            stop_latched = true;
        }

        /*
         * Detect a new, debounced press edge.
         */
        bool fresh_reset_press =
            update_reset_button(&reset_button);

        /*
         * A reset may clear the latch only when:
         *
         * 1. no fault is active, and
         * 2. a fresh button press has occurred.
         *
         * Holding the button through an active fault does not
         * create another fresh press when the fault disappears.
         */
        if (fresh_reset_press && !fault_active) {
            stop_latched = false;
        }

        /*
         * Normally energized stop output:
         *
         * latched STOP -> relay off
         * released     -> relay on
         */
        if (stop_latched) {
            relay_off();
        } else {
            relay_on();
        }

        /*
         * Print only when something changes.
         */
        if (
            fault_active != previous_fault ||
            stop_latched != previous_latch ||
            reset_button.stable_pressed != previous_reset
        ) {
            print_state(
                fault_active,
                stop_latched,
                reset_button.stable_pressed
            );

            previous_fault = fault_active;
            previous_latch = stop_latched;
            previous_reset = reset_button.stable_pressed;
        }

        sleep_ms(LOOP_INTERVAL_MS);
    }
}