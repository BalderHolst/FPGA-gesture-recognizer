#include <math.h>
#include <stdint.h>

#define IMG_W 50
#define IMG_H 50

#define WORLD_W 5000
#define WORLD_H 5000

#define LEAK 0.01f
#define BRIGHTEN 80.0f
#define MAX_BRIGHTNESS 255.0f

#define INT_DT 0.01f

#define CENTER_X (IMG_W / 2)
#define CENTER_Y (IMG_H / 2)

typedef struct {
    float data[IMG_W * IMG_H];
} Field;

typedef struct {
    float x, y;
} Vec2;

static Vec2 acc_vel = {0.0f, 0.0f};
static Vec2 acc_pos = {0.0f, 0.0f};
static Vec2 gyro_pos = {0.0f, 0.0f};

static inline void reset_imu_integrators(void) {
    acc_vel.x = 0.0f;
    acc_vel.y = 0.0f;
    acc_pos.x = 0.0f;
    acc_pos.y = 0.0f;
    gyro_pos.x = 0.0f;
    gyro_pos.y = 0.0f;
}

static inline void update_field_pos(Field *field, float x, float y) {
    // Dim the existing field a little on every update.
    for (int i = 0; i < IMG_W * IMG_H; i++) {
        field->data[i] *= (1.0f - LEAK);
    }

    // Map the Cartesian coordinates to the field coordinates.
    int px = CENTER_X + (int)x;
    int py = CENTER_Y - (int)y;

    // Ignore points outside the image.
    if (px < 0 || px >= IMG_W || py < 0 || py >= IMG_H) {
        return;
    }

    int idx = py * IMG_W + px;
    field->data[idx] = fminf(field->data[idx] + BRIGHTEN, MAX_BRIGHTNESS);
}

static inline void update_field_from_imu(Field *acc_field, Field *gyro_field,
                                         float acc_x, float acc_y,
                                         float gyro_x, float gyro_y,
                                         float dt) {
    // Integrate accelerometer data to get velocity and position.
    acc_vel.x += acc_x * dt;
    acc_vel.y += acc_y * dt;

    acc_pos.x += acc_vel.x * dt;
    acc_pos.y += acc_vel.y * dt;

    // Integrate gyroscope data to get position.
    gyro_pos.x += gyro_x * dt;
    gyro_pos.y += gyro_y * dt;

    // Update the field with the new position.
    update_field_pos(acc_field, acc_pos.x, acc_pos.y);
    update_field_pos(gyro_field, gyro_pos.x, gyro_pos.y);
}

static inline void field_to_image(Field *field, unsigned char *image_data) {
    for (int i = 0; i < IMG_W * IMG_H; i++) {
        float value = fminf(fmaxf(field->data[i], 0.0f), MAX_BRIGHTNESS);
        image_data[i] = (unsigned char)(value + 0.5f);
    }
}
