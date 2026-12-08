#ifndef GESTURE_CNN_1D_NORMALIZATION_H_IIR
#define GESTURE_CNN_1D_NORMALIZATION_H_IIR
#include "gesture_cnn_1d_network.h"
static const float cnn_normalization_mean[3] = {
    -34.9917068f, -555.753662f, 68.1364365f
};

static const float cnn_normalization_std[3] = {
    2491.57861f, 1937.57751f, 2841.29834f
};

static const char* const cnn_channel_names[CNN_INPUT_CHANNELS] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const cnn_gesture_names[CNN_CLASS_COUNT] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // GESTURE_CNN_1D_NORMALIZATION_H_IIR
