#ifndef GESTURE_CNN_1D_NORMALIZATION_H_RAW
#define GESTURE_CNN_1D_NORMALIZATION_H_RAW
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[6] = {
    -40.2214355f, -515.237854f, -8016.14648f, 138.534241f, 65.5998535f, -168.732071f
};

static const float cnn_normalization_std[6] = {
    2379.58838f, 1827.4165f, 2666.51147f, 4602.64404f, 2775.35864f, 5778.02734f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_RAW
