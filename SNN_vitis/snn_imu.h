#ifndef SNN_IMU_H
#define SNN_IMU_H

#include <stdint.h>
#include "snn_imu_weights.h"   // from train_SNN/hls_export/<raw|fir|iir>/ (found via -I)

// Name of the top function (= name of the IP and its driver). Default: snn_imu.
// Optional per component: CFLAG -DSNN_TOP=snn_iir and hls.syn.top = snn_iir.
#ifndef SNN_TOP
#define SNN_TOP snn_imu
#endif

// One call = one gesture window (SNN_T = 350 time steps).
//   spikes : one spike word per time step, bit k = input neuron k
//            [ACC_X_ON, ACC_X_OFF, ACC_Y_ON, ACC_Y_OFF, GYRO_Y_ON, GYRO_Y_OFF] (SNN_IN = 6)
//            stored as 16-bit words (upper bits unused) -> same AXI interface as before
//   scores : summed output membrane per class (integer, scaled by SNN_W_SCALE)
//   pred   : index of the predicted class (see snn_gesture_names)
void SNN_TOP(const uint16_t spikes[SNN_T], long long scores[SNN_OUT], int *pred);

#endif
