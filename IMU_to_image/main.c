#include <stdio.h>

#include "imu_to_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define SAMPLE_COUNT 120

typedef struct {
    float acc_x;
    float acc_y;
    float gyro_x;
    float gyro_y;
} ImuSample;

#define MOVE_RIGHT {1.0f, 0.0f, 1.0f, 0.0f}
#define MOVE_UP {0.0f, -1.0f, 0.0f, -1.0f}
#define MOVE_LEFT {-1.0f, 0.0f, -1.0f, 0.0f}
#define MOVE_DOWN {0.0f, 1.0f, 0.0f, 1.0f}

static const ImuSample square_samples[SAMPLE_COUNT] = {
    MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT,
    MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT,
    MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT,
    MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT,
    MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT,
    MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT, MOVE_RIGHT,

    MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP,
    MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP,
    MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP,
    MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP,
    MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP,
    MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP, MOVE_UP,

    MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT,
    MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT,
    MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT,
    MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT,
    MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT,
    MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT, MOVE_LEFT,

    MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN,
    MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN,
    MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN,
    MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN,
    MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN,
    MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN, MOVE_DOWN
};

#undef MOVE_RIGHT
#undef MOVE_UP
#undef MOVE_LEFT
#undef MOVE_DOWN

int main(void) {
    Field acc_field = {0};
    Field gyro_field = {0};
    unsigned char acc_image[IMG_W * IMG_H] = {0};
    unsigned char gyro_image[IMG_W * IMG_H] = {0};

    for (int i = 0; i < SAMPLE_COUNT; i++) {
        update_field_from_imu(
            &acc_field,
            &gyro_field,
            square_samples[i].acc_x,
            square_samples[i].acc_y,
            square_samples[i].gyro_x,
            square_samples[i].gyro_y,
            INT_DT
        );
    }

    field_to_image(&acc_field, acc_image);
    field_to_image(&gyro_field, gyro_image);

    if (!stbi_write_png("accelerometer_square.png", IMG_W, IMG_H, 1,
                        acc_image, IMG_W)) {
        fprintf(stderr, "Could not write accelerometer_square.png\n");
        return 1;
    }

    if (!stbi_write_png("gyro_square.png", IMG_W, IMG_H, 1,
                        gyro_image, IMG_W)) {
        fprintf(stderr, "Could not write gyro_square.png\n");
        return 1;
    }

    printf("Wrote accelerometer_square.png and gyro_square.png\n");
    return 0;
}
