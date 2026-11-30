#ifndef SNN_IMU_H
#define SNN_IMU_H

#include <stdint.h>
#include "snn_imu_weights.h"

// One call = one gesture window.
//   spikes : SNN_T spike words, bit k = input neuron k ([ax_ON, ax_OFF, ay_ON, ay_OFF, ...])
//   scores : summed output membrane per class (integer, scaled by SNN_W_SCALE)
//   pred   : index of the predicted class (see SNN_CLASSES)
void snn_imu(const uint16_t spikes[SNN_T], long long scores[SNN_OUT], int *pred);

#endif
