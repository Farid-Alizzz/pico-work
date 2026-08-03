#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"

#define BUMPER_1_PIN 18
#define BUMPER_2_PIN 19
#define BUMPER_3_PIN 20
#define BUMPER_4_PIN 21

#define PRINT_INTERVAL_MS 100

void initialize_bumper(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);

    /*
     * NC switch wiring:
     *
     * Released and connected:
     * GPIO -> COM -> NC -> GND
     * Reading = LOW = clear
     *
     * Pressed or disconnected:
     * Internal pull-up raises GPIO
     * Reading = HIGH = fault
     */
    gpio_pull_up(pin);
}

bool bumper_fault(uint pin) {
    return gpio_get(pin);
}

void print_bumper(
    const char *name,
    bool fault
) {
    printf(
        "%s=%s",
        name,
        fault ? "FAULT" : "CLEAR"
    );
}

int main(void) {
    stdio_init_all();

    initialize_bumper(BUMPER_1_PIN);
    initialize_bumper(BUMPER_2_PIN);
    initialize_bumper(BUMPER_3_PIN);
    initialize_bumper(BUMPER_4_PIN);

    sleep_ms(2000);

    printf("\nFour-bumper normally-closed test\n");
    printf("Released and connected = CLEAR\n");
    printf("Pressed or disconnected = FAULT\n\n");
    stdio_flush();

    while (true) {
        bool b1_fault = bumper_fault(BUMPER_1_PIN);
        bool b2_fault = bumper_fault(BUMPER_2_PIN);
        bool b3_fault = bumper_fault(BUMPER_3_PIN);
        bool b4_fault = bumper_fault(BUMPER_4_PIN);

        bool any_fault =
            b1_fault ||
            b2_fault ||
            b3_fault ||
            b4_fault;

        print_bumper("B1", b1_fault);
        printf(" | ");

        print_bumper("B2", b2_fault);
        printf(" | ");

        print_bumper("B3", b3_fault);
        printf(" | ");

        print_bumper("B4", b4_fault);
        printf(" | ");

        printf(
            "STOP_REQUEST=%s\n",
            any_fault ? "YES" : "NO"
        );

        stdio_flush();
        sleep_ms(PRINT_INTERVAL_MS);
    }
}