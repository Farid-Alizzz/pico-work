#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"

/* =========================================================
 * Pin assignments
 * ========================================================= */

/* Ultrasonic sensors */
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

/* Normally-closed bumpers */
#define BUMPER_1_PIN 18
#define BUMPER_2_PIN 19
#define BUMPER_3_PIN 20
#define BUMPER_4_PIN 21

/* Relay and reset button */
#define RELAY_PIN 22
#define RESET_BUTTON_PIN 26

/* =========================================================
 * Relay logic
 * ========================================================= */

#define RELAY_OFF_LEVEL 0
#define RELAY_ON_LEVEL 1

/* =========================================================
 * Ultrasonic configuration
 * ========================================================= */

/*
 * Six-millisecond ECHO listening window.
 */
#define ECHO_WINDOW_US 6000

/*
 * Temporary quiet diagnostic gap.
 *
 * This is intentionally slower than the guide-rate version.
 */
#define QUIET_GAP_US 50000

/*
 * Temporary obstacle threshold:
 * 400 mm = 40.0 cm
 */
#define ULTRASONIC_STOP_DISTANCE_MM 400

/*
 * Approximate measured blind-zone boundary.
 */
#define ULTRASONIC_BLIND_ZONE_MM 210

/*
 * Detailed ultrasonic report interval.
 */
#define ULTRASONIC_REPORT_INTERVAL_MS 500

/*
 * General system heartbeat interval.
 */
#define HEARTBEAT_INTERVAL_MS 1000

/* =========================================================
 * Reset-button configuration
 * ========================================================= */

#define RESET_DEBOUNCE_US 30000ULL

/* =========================================================
 * Data types
 * ========================================================= */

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

typedef struct {
    bool stable_pressed;
    bool previous_raw_pressed;
    uint64_t raw_change_time_us;
} reset_button_t;

/* =========================================================
 * Relay functions
 * ========================================================= */

static void relay_off(void) {
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
}

static void relay_on(void) {
    gpio_put(RELAY_PIN, RELAY_ON_LEVEL);
}

/* =========================================================
 * Bumper functions
 * ========================================================= */

static void initialize_bumper(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

static bool bumper_fault(uint pin) {
    /*
     * NC bumper:
     *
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

/* =========================================================
 * Reset-button functions
 * ========================================================= */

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

/*
 * Returns true only when a new debounced button press occurs.
 */
static bool update_reset_button(
    reset_button_t *button,
    uint64_t now_us
) {
    bool raw_pressed = raw_reset_pressed();

    if (raw_pressed != button->previous_raw_pressed) {
        button->previous_raw_pressed = raw_pressed;
        button->raw_change_time_us = now_us;
    }

    if (
        raw_pressed != button->stable_pressed &&
        (now_us - button->raw_change_time_us) >=
            RESET_DEBOUNCE_US
    ) {
        button->stable_pressed = raw_pressed;

        if (button->stable_pressed) {
            return true;
        }
    }

    return false;
}

/* =========================================================
 * Ultrasonic initialization
 * ========================================================= */

static void initialize_ultrasonic(
    uint trig_pin,
    uint echo_pin
) {
    gpio_init(trig_pin);
    gpio_set_dir(trig_pin, GPIO_OUT);
    gpio_put(trig_pin, 0);

    gpio_init(echo_pin);
    gpio_set_dir(echo_pin, GPIO_IN);
    gpio_pull_down(echo_pin);
}

static void initialize_all_ultrasonics(void) {
    initialize_ultrasonic(U1_TRIG_PIN, U1_ECHO_PIN);
    initialize_ultrasonic(U2_TRIG_PIN, U2_ECHO_PIN);
    initialize_ultrasonic(U3_TRIG_PIN, U3_ECHO_PIN);
    initialize_ultrasonic(U4_TRIG_PIN, U4_ECHO_PIN);
    initialize_ultrasonic(U5_TRIG_PIN, U5_ECHO_PIN);
    initialize_ultrasonic(U6_TRIG_PIN, U6_ECHO_PIN);
}

/* =========================================================
 * Grouped ultrasonic measurement
 * ========================================================= */

static void measure_three_sensor_group(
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
         * ECHO should be LOW before triggering.
         */
        if (gpio_get(echo_pins[i])) {
            results[i]->status = SENSOR_PRE_HIGH;
        }
    }

    /*
     * Send one simultaneous 10 us trigger pulse
     * to all three sensors in the group.
     */
    gpio_put_masked(trigger_mask, 0);
    sleep_us(2);

    gpio_put_masked(trigger_mask, trigger_mask);
    sleep_us(10);

    gpio_put_masked(trigger_mask, 0);

    uint64_t window_start_us = time_us_64();

    while (
        (time_us_64() - window_start_us) <
        ECHO_WINDOW_US
    ) {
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
                        ((uint64_t)results[i]->pulse_us *
                         343ULL) /
                        2000ULL
                    );

                results[i]->status = SENSOR_VALID;
            }
        }

        tight_loop_contents();
    }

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

/* =========================================================
 * Ultrasonic fault interpretation
 * ========================================================= */

static bool ultrasonic_obstacle_fault(
    measurement_t result
) {
    if (result.status != SENSOR_VALID) {
        return false;
    }

    return
        result.distance_mm <=
        ULTRASONIC_STOP_DISTANCE_MM;
}

static bool ultrasonic_health_fault(
    measurement_t result
) {
    /*
     * For this diagnostic version:
     *
     * PRE_HIGH = health fault
     * TIMEOUT = not treated as fault
     * OVER_RANGE = not treated as fault
     */
    return result.status == SENSOR_PRE_HIGH;
}

/* =========================================================
 * Ultrasonic reporting
 * ========================================================= */

static void print_measurement(
    const char *name,
    measurement_t result
) {
    if (result.status == SENSOR_VALID) {
        uint32_t whole_cm = result.distance_mm / 10;
        uint32_t decimal_mm = result.distance_mm % 10;

        printf(
            "%s=%lu.%lu cm",
            name,
            (unsigned long)whole_cm,
            (unsigned long)decimal_mm
        );

        if (
            result.distance_mm <=
            ULTRASONIC_STOP_DISTANCE_MM
        ) {
            printf("[STOP]");
        }

        if (
            result.distance_mm <
            ULTRASONIC_BLIND_ZONE_MM
        ) {
            printf("[BLIND-ZONE]");
        }
    } else if (result.status == SENSOR_TIMEOUT) {
        printf("%s=TIMEOUT", name);
    } else if (
        result.status == SENSOR_OVER_RANGE
    ) {
        printf("%s=OVER_RANGE", name);
    } else if (
        result.status == SENSOR_PRE_HIGH
    ) {
        printf("%s=PRE_HIGH[FAULT]", name);
    } else {
        printf("%s=INVALID", name);
    }
}

static void print_ultrasonic_report(
    measurement_t u1,
    measurement_t u2,
    measurement_t u3,
    measurement_t u4,
    measurement_t u5,
    measurement_t u6
) {
    printf("\nULTRASONIC GROUP A | ");
    print_measurement("U1", u1);
    printf(" | ");
    print_measurement("U3", u3);
    printf(" | ");
    print_measurement("U5", u5);
    printf("\n");

    printf("ULTRASONIC GROUP B | ");
    print_measurement("U2", u2);
    printf(" | ");
    print_measurement("U4", u4);
    printf(" | ");
    print_measurement("U6", u6);
    printf("\n");

    stdio_flush();
}

/* =========================================================
 * System-state reporting
 * ========================================================= */

static void print_system_state(
    bool bumper_fault_active,
    bool ultrasonic_obstacle_active,
    bool ultrasonic_health_active,
    bool stop_latched,
    bool reset_pressed
) {
    printf(
        "BUMPER=%s | ULTRA_OBSTACLE=%s | "
        "ULTRA_HEALTH=%s | LATCH=%s | RESET=%s | "
        "RELAY=%s | LED=%s\n",
        bumper_fault_active ? "FAULT" : "CLEAR",
        ultrasonic_obstacle_active ? "FAULT" : "CLEAR",
        ultrasonic_health_active ? "FAULT" : "CLEAR",
        stop_latched ? "STOPPED" : "RELEASED",
        reset_pressed ? "PRESSED" : "RELEASED",
        stop_latched ? "OFF" : "ON",
        stop_latched ? "OFF" : "ON"
    );

    stdio_flush();
}

/* =========================================================
 * Main
 * ========================================================= */

int main(void) {
    /*
     * Establish STOP immediately.
     */
    gpio_init(RELAY_PIN);
    gpio_put(RELAY_PIN, RELAY_OFF_LEVEL);
    gpio_set_dir(RELAY_PIN, GPIO_OUT);
    relay_off();

    initialize_all_ultrasonics();

    initialize_bumper(BUMPER_1_PIN);
    initialize_bumper(BUMPER_2_PIN);
    initialize_bumper(BUMPER_3_PIN);
    initialize_bumper(BUMPER_4_PIN);

    initialize_reset_button();

    stdio_init_all();
    sleep_ms(2000);

    /*
     * Every startup begins latched in STOP.
     */
    bool stop_latched = true;

    bool initial_reset_pressed =
        raw_reset_pressed();

    reset_button_t reset_button = {
        .stable_pressed = initial_reset_pressed,
        .previous_raw_pressed = initial_reset_pressed,
        .raw_change_time_us = time_us_64()
    };

    uint64_t last_ultrasonic_report_us =
        time_us_64();

    uint64_t last_heartbeat_us =
        time_us_64();

    bool previous_bumper_fault =
        any_bumper_fault();

    bool previous_ultrasonic_obstacle = false;
    bool previous_ultrasonic_health = false;
    bool previous_latch = stop_latched;
    bool previous_reset =
        reset_button.stable_pressed;

    printf("\nIntegration Test - Stage 2 Diagnostic\n");
    printf("Watchdog temporarily disabled\n");
    printf("Quiet ultrasonic gap: %u us\n", QUIET_GAP_US);

    printf(
        "Temporary ultrasonic STOP threshold: "
        "%u.%u cm\n",
        ULTRASONIC_STOP_DISTANCE_MM / 10,
        ULTRASONIC_STOP_DISTANCE_MM % 10
    );

    printf("\nENTERING MAIN INTEGRATION LOOP\n");
    printf("Relay begins OFF because latch begins STOPPED\n");
    printf(
        "Reset works only when bumper and ultrasonic "
        "faults are clear\n\n"
    );

    stdio_flush();

    while (true) {
        measurement_t u1;
        measurement_t u2;
        measurement_t u3;
        measurement_t u4;
        measurement_t u5;
        measurement_t u6;

        /*
         * Check bumpers before ultrasonic measurements.
         */
        bool bumper_fault_active =
            any_bumper_fault();

        /*
         * Group A: U1, U3, U5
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

        bumper_fault_active =
            bumper_fault_active ||
            any_bumper_fault();

        sleep_us(QUIET_GAP_US);

        /*
         * Group B: U2, U4, U6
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

        bumper_fault_active =
            bumper_fault_active ||
            any_bumper_fault();

        sleep_us(QUIET_GAP_US);

        bool ultrasonic_obstacle_active =
            ultrasonic_obstacle_fault(u1) ||
            ultrasonic_obstacle_fault(u2) ||
            ultrasonic_obstacle_fault(u3) ||
            ultrasonic_obstacle_fault(u4) ||
            ultrasonic_obstacle_fault(u5) ||
            ultrasonic_obstacle_fault(u6);

        bool ultrasonic_health_active =
            ultrasonic_health_fault(u1) ||
            ultrasonic_health_fault(u2) ||
            ultrasonic_health_fault(u3) ||
            ultrasonic_health_fault(u4) ||
            ultrasonic_health_fault(u5) ||
            ultrasonic_health_fault(u6);

        bool any_fault =
            bumper_fault_active ||
            ultrasonic_obstacle_active ||
            ultrasonic_health_active;

        /*
         * Any active fault sets the latch.
         */
        if (any_fault) {
            stop_latched = true;
        }

        uint64_t now_us = time_us_64();

        bool fresh_reset_press =
            update_reset_button(
                &reset_button,
                now_us
            );

        /*
         * Reset releases the latch only when every included
         * fault source is currently clear.
         */
        if (fresh_reset_press && !any_fault) {
            stop_latched = false;
        }

        if (stop_latched) {
            relay_off();
        } else {
            relay_on();
        }

        /*
         * Print immediately when an important state changes.
         */
        if (
            bumper_fault_active !=
                previous_bumper_fault ||
            ultrasonic_obstacle_active !=
                previous_ultrasonic_obstacle ||
            ultrasonic_health_active !=
                previous_ultrasonic_health ||
            stop_latched != previous_latch ||
            reset_button.stable_pressed !=
                previous_reset
        ) {
            print_system_state(
                bumper_fault_active,
                ultrasonic_obstacle_active,
                ultrasonic_health_active,
                stop_latched,
                reset_button.stable_pressed
            );

            previous_bumper_fault =
                bumper_fault_active;

            previous_ultrasonic_obstacle =
                ultrasonic_obstacle_active;

            previous_ultrasonic_health =
                ultrasonic_health_active;

            previous_latch = stop_latched;

            previous_reset =
                reset_button.stable_pressed;
        }

        now_us = time_us_64();

        /*
         * Print all six ultrasonic results every 500 ms.
         */
        if (
            (now_us - last_ultrasonic_report_us) >=
            ((uint64_t)
                ULTRASONIC_REPORT_INTERVAL_MS *
             1000ULL)
        ) {
            last_ultrasonic_report_us = now_us;

            print_ultrasonic_report(
                u1,
                u2,
                u3,
                u4,
                u5,
                u6
            );
        }

        /*
         * Print overall state every second.
         */
        if (
            (now_us - last_heartbeat_us) >=
            ((uint64_t)HEARTBEAT_INTERVAL_MS *
             1000ULL)
        ) {
            last_heartbeat_us = now_us;

            printf(
                "HEARTBEAT | BUMPER=%s | "
                "ULTRA_OBSTACLE=%s | "
                "ULTRA_HEALTH=%s | "
                "LATCH=%s | RELAY=%s\n",
                bumper_fault_active ?
                    "FAULT" : "CLEAR",
                ultrasonic_obstacle_active ?
                    "FAULT" : "CLEAR",
                ultrasonic_health_active ?
                    "FAULT" : "CLEAR",
                stop_latched ?
                    "STOPPED" : "RELEASED",
                stop_latched ?
                    "OFF" : "ON"
            );

            stdio_flush();
        }
    }
}