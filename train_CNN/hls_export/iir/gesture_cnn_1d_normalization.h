#ifndef GESTURE_CNN_1D_NORMALIZATION_H_IIR
#define GESTURE_CNN_1D_NORMALIZATION_H_IIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[6] = {
    -40.1444206f, -515.907288f, -7921.33789f, 137.830597f, 64.799118f, -167.87262f
};

static const float cnn_normalization_std[6] = {
    2331.27197f, 1816.45581f, 2689.97754f, 4573.49414f, 2655.59644f, 5770.50293f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "ACC_Z", "GYRO_X", "GYRO_Y", "GYRO_Z"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_IIR
