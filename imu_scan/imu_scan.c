#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define I2C_PORT i2c0
#define SDA_PIN 16
#define SCL_PIN 17
#define I2C_SPEED_HZ 100000

#define ICM_ADDRESS_LOW  0x68
#define ICM_ADDRESS_HIGH 0x69

#define REG_ACCEL_DATA_X1 0x1F
#define REG_PWR_MGMT0     0x4E
#define REG_ACCEL_CONFIG0 0x50
#define REG_WHO_AM_I      0x75

#define EXPECTED_WHO_AM_I 0x47

/*
 * Temporary bring-up threshold.
 * This is not yet a validated final safety threshold.
 */
#define TILT_FAULT_DEGREES 25.0f

#define CALIBRATION_SAMPLES 50
#define SAMPLE_INTERVAL_MS 100

typedef struct {
    float x_g;
    float y_g;
    float z_g;
} accel_vector_t;

static uint8_t imu_address = 0;

static bool write_register(
    uint8_t address,
    uint8_t register_address,
    uint8_t value
) {
    uint8_t data[2] = {
        register_address,
        value
    };

    int result = i2c_write_blocking(
        I2C_PORT,
        address,
        data,
        2,
        false
    );

    return result == 2;
}

static bool read_registers(
    uint8_t address,
    uint8_t start_register,
    uint8_t *buffer,
    size_t length
) {
    int write_result = i2c_write_blocking(
        I2C_PORT,
        address,
        &start_register,
        1,
        true
    );

    if (write_result != 1) {
        return false;
    }

    int read_result = i2c_read_blocking(
        I2C_PORT,
        address,
        buffer,
        length,
        false
    );

    return read_result == (int)length;
}

static bool read_one_register(
    uint8_t address,
    uint8_t register_address,
    uint8_t *value
) {
    return read_registers(
        address,
        register_address,
        value,
        1
    );
}

static bool find_imu(void) {
    uint8_t possible_addresses[2] = {
        ICM_ADDRESS_LOW,
        ICM_ADDRESS_HIGH
    };

    for (int i = 0; i < 2; i++) {
        uint8_t who_am_i = 0;

        if (
            read_one_register(
                possible_addresses[i],
                REG_WHO_AM_I,
                &who_am_i
            )
        ) {
            printf(
                "Address 0x%02X responded; WHO_AM_I=0x%02X\n",
                possible_addresses[i],
                who_am_i
            );

            if (who_am_i == EXPECTED_WHO_AM_I) {
                imu_address = possible_addresses[i];
                return true;
            }
        }
    }

    return false;
}

static bool configure_imu(void) {
    /*
     * ACCEL_CONFIG0 = 0x68
     *
     * Bits 7:5 = 011 -> +/-2 g
     * Bits 3:0 = 1000 -> 100 Hz
     */
    if (
        !write_register(
            imu_address,
            REG_ACCEL_CONFIG0,
            0x68
        )
    ) {
        return false;
    }

    /*
     * PWR_MGMT0 = 0x03
     *
     * Gyroscope off.
     * Accelerometer in Low Noise mode.
     */
    if (
        !write_register(
            imu_address,
            REG_PWR_MGMT0,
            0x03
        )
    ) {
        return false;
    }

    /*
     * Datasheet requires at least 200 us after changing
     * the accelerometer power mode before more writes.
     */
    sleep_us(500);

    /*
     * Allow several 100 Hz samples to become available.
     */
    sleep_ms(100);

    return true;
}

static bool read_acceleration(accel_vector_t *acceleration) {
    uint8_t raw_data[6];

    if (
        !read_registers(
            imu_address,
            REG_ACCEL_DATA_X1,
            raw_data,
            sizeof(raw_data)
        )
    ) {
        return false;
    }

    int16_t raw_x =
        (int16_t)(
            ((uint16_t)raw_data[0] << 8) |
            raw_data[1]
        );

    int16_t raw_y =
        (int16_t)(
            ((uint16_t)raw_data[2] << 8) |
            raw_data[3]
        );

    int16_t raw_z =
        (int16_t)(
            ((uint16_t)raw_data[4] << 8) |
            raw_data[5]
        );

    /*
     * At +/-2 g, sensitivity is 16384 counts per g.
     */
    acceleration->x_g = raw_x / 16384.0f;
    acceleration->y_g = raw_y / 16384.0f;
    acceleration->z_g = raw_z / 16384.0f;

    return true;
}

static float vector_magnitude(accel_vector_t vector) {
    return sqrtf(
        vector.x_g * vector.x_g +
        vector.y_g * vector.y_g +
        vector.z_g * vector.z_g
    );
}

static float calculate_tilt_degrees(
    accel_vector_t reference,
    accel_vector_t current
) {
    float reference_magnitude = vector_magnitude(reference);
    float current_magnitude = vector_magnitude(current);

    if (
        reference_magnitude < 0.1f ||
        current_magnitude < 0.1f
    ) {
        return 180.0f;
    }

    float dot_product =
        reference.x_g * current.x_g +
        reference.y_g * current.y_g +
        reference.z_g * current.z_g;

    float cosine_angle =
        dot_product /
        (reference_magnitude * current_magnitude);

    /*
     * Clamp for floating-point rounding.
     */
    if (cosine_angle > 1.0f) {
        cosine_angle = 1.0f;
    }

    if (cosine_angle < -1.0f) {
        cosine_angle = -1.0f;
    }

    return acosf(cosine_angle) * 57.2957795f;
}

static bool calibrate_level_reference(
    accel_vector_t *reference
) {
    accel_vector_t total = {
        0.0f,
        0.0f,
        0.0f
    };

    printf("\nKeep the breadboard level and still.\n");
    printf("Calibration starts now...\n");
    stdio_flush();

    for (int sample = 0; sample < CALIBRATION_SAMPLES; sample++) {
        accel_vector_t current;

        if (!read_acceleration(&current)) {
            printf(
                "Calibration failed: I2C connection lost "
                "at sample %d\n",
                sample + 1
            );

            return false;
        }

        total.x_g += current.x_g;
        total.y_g += current.y_g;
        total.z_g += current.z_g;

        if ((sample % 10) == 0) {
            printf(
                "Calibration sample %d/%d\n",
                sample + 1,
                CALIBRATION_SAMPLES
            );
            stdio_flush();
        }

        sleep_ms(20);
    }

    reference->x_g =
        total.x_g / CALIBRATION_SAMPLES;

    reference->y_g =
        total.y_g / CALIBRATION_SAMPLES;

    reference->z_g =
        total.z_g / CALIBRATION_SAMPLES;

    printf("\nCalibration complete\n");
    printf(
        "Reference: X=%.3f g | Y=%.3f g | Z=%.3f g\n",
        reference->x_g,
        reference->y_g,
        reference->z_g
    );

    stdio_flush();

    return true;
}

int main(void) {
    stdio_init_all();

    i2c_init(I2C_PORT, I2C_SPEED_HZ);

    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);

    gpio_pull_up(SDA_PIN);
    gpio_pull_up(SCL_PIN);

    sleep_ms(2000);

    printf("\nICM-42688P tilt fault test\n");
    printf("SDA=GP%d | SCL=GP%d\n", SDA_PIN, SCL_PIN);
    printf(
        "Temporary tilt threshold: %.1f degrees\n",
        TILT_FAULT_DEGREES
    );
    stdio_flush();

    while (true) {
        /*
         * Search again after any connection loss.
         */
        while (!find_imu()) {
            printf(
                "IMU_NOT_FOUND - check loose header contact\n"
            );
            stdio_flush();
            sleep_ms(1000);
        }

        printf(
            "ICM-42688P confirmed at 0x%02X\n",
            imu_address
        );

        if (!configure_imu()) {
            printf("IMU_CONFIGURATION_FAILED\n");
            stdio_flush();
            imu_address = 0;
            sleep_ms(1000);
            continue;
        }

        accel_vector_t reference;

        if (!calibrate_level_reference(&reference)) {
            printf("CONNECTION_LOST - restarting search\n");
            stdio_flush();
            imu_address = 0;
            sleep_ms(1000);
            continue;
        }

        printf("\nTilt the entire breadboard slowly.\n\n");
        stdio_flush();

        while (true) {
            accel_vector_t current;

            if (!read_acceleration(&current)) {
                printf(
                    "CONNECTION_LOST - restarting IMU search\n"
                );
                stdio_flush();
                imu_address = 0;
                break;
            }

            float tilt_degrees =
                calculate_tilt_degrees(reference, current);

            bool imu_tilt_fault =
                tilt_degrees >= TILT_FAULT_DEGREES;

            printf(
                "X=% .3f g | Y=% .3f g | Z=% .3f g "
                "| tilt=%5.1f deg "
                "| imu_tilt_fault=%s\n",
                current.x_g,
                current.y_g,
                current.z_g,
                tilt_degrees,
                imu_tilt_fault ? "TRUE" : "FALSE"
            );

            stdio_flush();
            sleep_ms(SAMPLE_INTERVAL_MS);
        }

        sleep_ms(1000);
    }
}