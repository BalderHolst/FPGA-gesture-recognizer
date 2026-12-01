#include <math.h>
#include <string.h>

#define IMG_W 50
#define IMG_H 50

#define WORLD_W 10000.0f
#define WORLD_H 10000.0f

#define LEAK 0.005f
#define BRIGHTEN 255.0f
#define MAX_BRIGHTNESS 255.0f

#define CENTERING_VEL_LEAK 0.007f
#define CENTERING_LEAK 0.005f

#define INT_DT 0.01f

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
static Vec2 gyro_pos = {0.0f, 0.0f};
static Vec2 acc_previous = {0.0f, 0.0f};
static Vec2 acc_relative = {0.0f, 0.0f};
static int acc_history_initialized = 0;

static inline void reset_imu_integrators(void) {
    acc_vel.x = 0.0f;
    acc_vel.y = 0.0f;
    acc_pos.x = 0.0f;
    acc_pos.y = 0.0f;
    gyro_pos.x = 0.0f;
    gyro_pos.y = 0.0f;
    acc_previous.x = 0.0f;
    acc_previous.y = 0.0f;
    acc_relative.x = 0.0f;
    acc_relative.y = 0.0f;
    acc_history_initialized = 0;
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

static inline void update_field_from_imu(Field *acc_field, Field *gyro_field,
                                         float acc_x, float acc_y,
                                         float gyro_x, float gyro_y,
                                         float dt) {
    if (!acc_history_initialized) {
        acc_previous.x = acc_x;
        acc_previous.y = acc_y;
        acc_history_initialized = 1;
    } else {
        acc_relative.x += (acc_x - acc_previous.x);
        acc_relative.y += (acc_y - acc_previous.y);
    }

    acc_previous.x = acc_x;
    acc_previous.y = acc_y;

    acc_vel.x += acc_relative.x * dt;
    acc_vel.y += acc_relative.y * dt;

    acc_pos.x += acc_vel.x * dt;
    acc_pos.y += acc_vel.y * dt;

    gyro_pos.x += gyro_x * dt;
    gyro_pos.y += gyro_y * dt;

    update_field_pos(acc_field, acc_pos.x * IMG_W / WORLD_W, acc_pos.y * IMG_H / WORLD_H);
    update_field_pos(gyro_field, gyro_pos.x * IMG_W / WORLD_W, gyro_pos.y * IMG_H / WORLD_H);

    acc_vel.x *= (1.0f - CENTERING_VEL_LEAK);
    acc_vel.y *= (1.0f - CENTERING_VEL_LEAK);
    acc_pos.x *= (1.0f - CENTERING_LEAK);
    acc_pos.y *= (1.0f - CENTERING_LEAK);
    gyro_pos.x *= (1.0f - CENTERING_LEAK);
    gyro_pos.y *= (1.0f - CENTERING_LEAK);
}

static inline void field_to_image(const Field *field, unsigned char *image_data) {
    for (int i = 0; i < IMG_W * IMG_H; i++) {
        float value = fminf(fmaxf(field->data[i], 0.0f), MAX_BRIGHTNESS);
        image_data[i] = (unsigned char)(value + 0.5f);
    }
}
