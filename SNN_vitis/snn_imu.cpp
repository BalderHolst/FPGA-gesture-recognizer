// Streaming SNN for IMU gestures: SNN_IN spike inputs -> 64 LIF -> 5 leaky outputs.
// Bit-exact with integer_forward() in train_SNN/train_SNNs.ipynb.
#include "snn_imu.h"

void SNN_TOP(const uint16_t spikes[SNN_T], long long scores[SNN_OUT], int *pred) {
// depth >= SNN_T (350) for the co-simulation; 512 leaves room for longer windows
#pragma HLS INTERFACE m_axi     port=spikes offset=slave bundle=gmem depth=512
#pragma HLS INTERFACE s_axilite port=scores
#pragma HLS INTERFACE s_axilite port=pred
#pragma HLS INTERFACE s_axilite port=return

    // neuron state = the network's memory, kept on chip for one window
    int32_t   mem1[SNN_HIDDEN];
    uint8_t   spk1[SNN_HIDDEN];
    int32_t   mem2[SNN_OUT];
    long long score[SNN_OUT];
#pragma HLS ARRAY_PARTITION variable=SNN_W1 dim=2 complete
#pragma HLS ARRAY_PARTITION variable=mem2 complete
#pragma HLS ARRAY_PARTITION variable=score complete

INIT_H:
    for (int h = 0; h < SNN_HIDDEN; h++) { mem1[h] = 0; spk1[h] = 0; }
INIT_O:
    for (int c = 0; c < SNN_OUT; c++) { mem2[c] = 0; score[c] = 0; }

TIME:
    for (int t = 0; t < SNN_T; t++) {
        uint16_t s = spikes[t];

        // ---- hidden layer: integrate input spikes, leak, reset, fire ----
    HIDDEN:
        for (int h = 0; h < SNN_HIDDEN; h++) {
#pragma HLS PIPELINE II=1
            int32_t acc = SNN_B1[h];
        IN:
            for (int i = 0; i < SNN_IN; i++) {
                if ((s >> i) & 1) acc += SNN_W1[h][i];  // binary spike: add, no multiply
            }
            int32_t leak = (int32_t)(((long long)mem1[h] * SNN_BETA1_Q + (1 << (SNN_BETA_SHIFT - 1))) >> SNN_BETA_SHIFT);
            int32_t m = leak + acc - (spk1[h] ? SNN_VTH : 0);   // reset by subtraction (previous spike)
            mem1[h] = m;
            spk1[h] = (m > SNN_VTH) ? 1 : 0;                    // fire
        }

        // ---- output layer: leaky integrators, no spikes, no reset ----
    OUT:
        for (int c = 0; c < SNN_OUT; c++) {
            int32_t acc = SNN_B2[c];
        HID:
            for (int h = 0; h < SNN_HIDDEN; h++) {
#pragma HLS PIPELINE II=1
                if (spk1[h]) acc += SNN_W2[c][h];
            }
            int32_t leak = (int32_t)(((long long)mem2[c] * SNN_BETA2_Q + (1 << (SNN_BETA_SHIFT - 1))) >> SNN_BETA_SHIFT);
            mem2[c] = leak + acc;
            score[c] += mem2[c];                                // temporal readout
        }
    }

    // ---- prediction = class with the highest summed membrane ----
    int best = 0;
    long long best_val = score[0];
ARGMAX:
    for (int c = 0; c < SNN_OUT; c++) {
        scores[c] = score[c];
        if (score[c] > best_val) { best_val = score[c]; best = c; }
    }
    *pred = best;
}
