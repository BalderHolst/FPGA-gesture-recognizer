#ifndef GESTURE_CNN_1D_NORMALIZATION_H_RAW
#define GESTURE_CNN_1D_NORMALIZATION_H_RAW
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -35.9099159f, -556.601379f, 68.7817535f
};

static const float cnn_normalization_std[3] = {
    2544.24146f, 1947.00647f, 2972.02466f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_RAW
