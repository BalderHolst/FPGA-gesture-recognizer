#pragma once

#include "app_config.h"
#include "accelerator_io.h"
#include "cnn_inference.h"
#include "dfx_loader.h"
#include "snn_inference.h"
#include "timing.h"
#include "uart_interface.h"

#include "xil_printf.h"
#include "xstatus.h"

// Classifies one window with the selected network and prints the prediction.
namespace inference {

struct StepTimes {
    XTime prepare;    // normalization, and spike encoding for the SNN
    XTime transfer;   // input copy and register setup
    XTime inference;  // accelerator start to done, including its own AXI transfers
    XTime output;     // reading and printing the result until the UART is idle
    XTime ready;      // time at which the accelerator was done
};

static float window[APP_CNN_INPUT_SAMPLES * APP_CNN_INPUT_CHANNELS];
static u32 sequence = 0;
static const char *gesture_names[APP_CNN_CLASS_COUNT] = {
    "circle", "square", "triangle", "stroke", "idle"
};

// Output format:
//   <model> <filter> <class index> <class name> <five class scores>
//   seq=<predictions since start-up> time_ms=<time of the newest sample>
// The scores are "-" for the SNN, because they cannot be read from the hardware.
static void print_prediction(Network network, int prediction, XTime sample_time)
{
    xil_printf(
        "%s %s %d %s",
        network_type_name(network),
        network_name(network),
        prediction,
        gesture_names[prediction]
    );
    for (u32 class_index = 0; class_index < APP_CNN_CLASS_COUNT; ++class_index) {
        if (is_snn(network)) {
            xil_printf(" -");
        } else {
            xil_printf(" %d", (int)cnn::logits[class_index]);
        }
    }
    xil_printf(
        " seq=%d time_ms=%d\r\n",
        (int)sequence,
        (int)timing::milliseconds_since_boot(sample_time)
    );
}

// The window must already be filtered like the training data of the network.
static int run(Network network, XTime sample_time, StepTimes *times)
{
    const bool snn_selected = is_snn(network);

    if (dfx::configure_network(network) != XST_SUCCESS) {
        xil_printf("ERROR network configuration failed\r\n");
        return XST_FAILURE;
    }

    const XTime start = timing::now();
    if ((snn_selected
            ? snn::prepare(network, window)
            : cnn::prepare(network, window)) != XST_SUCCESS) {
        xil_printf("ERROR input preparation failed\r\n");
        return XST_FAILURE;
    }
    const XTime prepared = timing::now();
    if ((snn_selected ? snn::transfer() : cnn::transfer()) != XST_SUCCESS) {
        xil_printf("ERROR input transfer failed\r\n");
        return XST_FAILURE;
    }
    const XTime transferred = timing::now();
    if (accelerator::run() != XST_SUCCESS) {
        xil_printf("ERROR accelerator timed out\r\n");
        return XST_FAILURE;
    }
    const XTime inferred = timing::now();

    const int prediction =
        snn_selected ? snn::read_prediction() : cnn::read_prediction();
    if (prediction < 0 || prediction >= (int)APP_CNN_CLASS_COUNT) {
        xil_printf("ERROR invalid prediction %d\r\n", prediction);
        return XST_FAILURE;
    }
    ++sequence;
    print_prediction(network, prediction, sample_time);
    uart::wait_until_sent();
    const XTime sent = timing::now();

    times->prepare = prepared - start;
    times->transfer = transferred - prepared;
    times->inference = inferred - transferred;
    times->output = sent - inferred;
    times->ready = inferred;
    return XST_SUCCESS;
}

}  // namespace inference
