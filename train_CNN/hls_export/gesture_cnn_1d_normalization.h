#ifndef GESTURE_CNN_1D_NORMALIZATION_H_
#define GESTURE_CNN_1D_NORMALIZATION_H_

#define CNN_NORM_INPUT_SAMPLES 350
#define CNN_NORM_CHANNEL_COUNT 3
#define CNN_NORM_CLASS_COUNT 5

// Input channel order: ACC_X, ACC_Y, GYRO_Y
static const float cnn_normalization_mean[3] = {
    -109.277176f, -408.07019f, 40.1031952f
};

static const float cnn_normalization_std[3] = {
    2518.82471f, 1840.66479f, 2960.11743f
};

static const char* const cnn_channel_names[CNN_NORM_CHANNEL_COUNT] = {
    "ACC_X", "ACC_Y", "GYRO_Y"
};
static const char* const cnn_gesture_names[CNN_NORM_CLASS_COUNT] = {
    "circle", "square", "triangle", "stroke", "idle"
};

#endif  // GESTURE_CNN_1D_NORMALIZATION_H_
