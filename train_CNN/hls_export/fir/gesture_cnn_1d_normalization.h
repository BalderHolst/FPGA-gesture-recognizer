#ifndef GESTURE_CNN_1D_NORMALIZATION_H_FIR
#define GESTURE_CNN_1D_NORMALIZATION_H_FIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -48.8551025f, -731.145569f, 63.5650101f
};

static const float cnn_normalization_std[3] = {
    2772.53296f, 2081.18921f, 3145.53418f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_FIR
