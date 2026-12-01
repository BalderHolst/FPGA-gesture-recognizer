#include <math.h>
#include <string.h>

#define IMG_W 30
#define IMG_H 30

#define WORLD_W 70.0f
#define WORLD_H 70.0f

#define LEAK 0.005f
#define BRIGHTEN 255.0f
#define MAX_BRIGHTNESS 255.0f

#define INT_DT 0.01f
/* MPU-6050 default +/-500 deg/s range. */
#define GYRO_SENSITIVITY_LSB_PER_DPS 65.5f
#define PI_F 3.14159265358979323846f

#define CENTER_X (IMG_W / 2)
#define CENTER_Y (IMG_H / 2)

typedef struct {
    float x, y;
} Vec2;

typedef struct {
    float data[IMG_W * IMG_H];
} Field;

static Vec2 acc_vel = {0.0f, 0.0f};
static Vec2 acc_pos = {0.0f, 0.0f};
static float gyro_y_angle = 0.0f;

static inline void reset_imu_integrators(void) {
    acc_vel.x = 0.0f;
    acc_vel.y = 0.0f;
    acc_pos.x = 0.0f;
    acc_pos.y = 0.0f;
    gyro_y_angle = 0.0f;
}

static inline void clear_field(Field *field) {
    memset(field->data, 0, sizeof(field->data));
}

static inline void update_field_pos(Field *field, float x, float y) {
    for (int i = 0; i < IMG_W * IMG_H; i++) {
        field->data[i] *= (1.0f - LEAK);
    }

    int px = CENTER_X + (int)x;
    int py = CENTER_Y - (int)y;
    if (px < 0 || px >= IMG_W || py < 0 || py >= IMG_H) {
        return;
    }

    int idx = py * IMG_W + px;
    field->data[idx] = fminf(field->data[idx] + BRIGHTEN, MAX_BRIGHTNESS);
}

static inline void update_field_from_imu(Field *acc_field,
                                         float acc_x, float acc_z,
                                         float gyro_y,
                                         float dt) {
    gyro_y_angle += gyro_y * dt * (PI_F / (180.0f * GYRO_SENSITIVITY_LSB_PER_DPS));

    const float cos_angle = cosf(gyro_y_angle);
    const float sin_angle = sinf(gyro_y_angle);
    /* Rotate the sensor-frame ACC_X/ACC_Z vector into the reference frame. */
    const float rotated_acc_x = cos_angle * acc_x + sin_angle * acc_z;
    const float rotated_acc_z = -sin_angle * acc_x + cos_angle * acc_z;

    acc_vel.x += rotated_acc_x * dt;
    acc_vel.y += rotated_acc_z * dt;
    acc_pos.x += acc_vel.x * dt;
    acc_pos.y += acc_vel.y * dt;

    update_field_pos(acc_field, acc_pos.x * IMG_W / WORLD_W, acc_pos.y * IMG_H / WORLD_H);
}

static inline void field_to_image(const Field *field, unsigned char *image_data) {
    for (int i = 0; i < IMG_W * IMG_H; i++) {
        float value = fminf(fmaxf(field->data[i], 0.0f), MAX_BRIGHTNESS);
        image_data[i] = (unsigned char)(value + 0.5f);
    }
}
