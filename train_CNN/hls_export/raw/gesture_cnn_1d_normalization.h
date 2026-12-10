#ifndef GESTURE_CNN_1D_NORMALIZATION_H_RAW
#define GESTURE_CNN_1D_NORMALIZATION_H_RAW
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -45.6175117f, -735.777527f, 67.0879364f
};

static const float cnn_normalization_std[3] = {
    2840.04077f, 2109.14575f, 3346.86816f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_RAW
