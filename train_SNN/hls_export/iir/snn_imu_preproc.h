#ifndef SNN_IMU_PREPROC_H_IIR
#define SNN_IMU_PREPROC_H_IIR
static const float SNN_NORM_MEAN[3] = {-34.9917068f, -555.753662f, 68.1364365f};

static const float SNN_NORM_STD[3] = {2491.57861f, 1937.57751f, 2841.29834f};

static const float SNN_DELTA_THRESHOLD = 0.3f;
static const float SNN_FILTER_B[3] = {0.0431067313f, 0.0862134627f, 0.0431067313f};

static const float SNN_FILTER_A[3] = {1.0f, -1.33290695f, 0.50533388f};

static const char* const snn_channel_names[3] = {"ACC_X", "ACC_Y", "GYRO_Y"};
static const char* const snn_gesture_names[5] = {"circle", "square", "triangle", "stroke", "idle"};
#endif  // SNN_IMU_PREPROC_H_IIR
