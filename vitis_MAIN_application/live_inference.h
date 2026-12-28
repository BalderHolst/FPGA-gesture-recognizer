#pragma once

#include "app_config.h"
#include "dfx_loader.h"
#include "inference.h"
#include "sampler.h"
#include "timing.h"
#include "uart_interface.h"

#include "xil_printf.h"
#include "xstatus.h"

namespace live {

#define LIVE_INFERENCE_INTERVAL_COUNTS (COUNTS_PER_SECOND / 10U)

struct Measurements {
    timing::Statistic window;
    timing::Statistic prepare;
    timing::Statistic transfer;
    timing::Statistic inference;
    timing::Statistic output;
    timing::Statistic total;
    timing::Statistic response;
};

static Network network = Network::none;
static bool running = false;
static XTime next_inference;
static Measurements measurements;
static u32 predictions_left = 0;  // 0: run until STOP

static bool is_running(void)
{
    return running;
}

static ImuFilter imu_filter_for_network(Network selected_network)
{
    switch (selected_network) {
        case Network::cnn_raw:
        case Network::snn_raw:
            return ImuFilter::raw;
        case Network::cnn_fir:
        case Network::snn_fir:
            return ImuFilter::fir;
        case Network::cnn_iir:
        case Network::snn_iir:
            return ImuFilter::iir;
        case Network::none:
            return ImuFilter::none;
    }
    return ImuFilter::none;
}

// The network with the other model type and the same filter.
static Network other_model(Network selected_network)
{
    switch (selected_network) {
        case Network::cnn_raw:
            return Network::snn_raw;
        case Network::cnn_fir:
            return Network::snn_fir;
        case Network::cnn_iir:
            return Network::snn_iir;
        case Network::snn_raw:
            return Network::cnn_raw;
        case Network::snn_fir:
            return Network::cnn_fir;
        case Network::snn_iir:
            return Network::cnn_iir;
        case Network::none:
            return Network::none;
    }
    return Network::none;
}

static int start_sampling(Network selected_network)
{
    const ImuFilter filter = imu_filter_for_network(selected_network);
    if (filter == ImuFilter::none) {
        return XST_FAILURE;
    }
    const bool filter_changes = filter != dfx::loaded_imu_filter;
    sampler::stop();
    if (dfx::configure_imu_filter(filter) != XST_SUCCESS ||
        dfx::configure_network(selected_network) != XST_SUCCESS) {
        return XST_FAILURE;
    }
    sampler::start(filter_changes ? SAMPLER_WARMUP_SAMPLES : 0U);
    return XST_SUCCESS;
}

static int start(Network selected_network, u32 prediction_limit)
{
    if (start_sampling(selected_network) != XST_SUCCESS) {
        return XST_FAILURE;
    }
    network = selected_network;
    predictions_left = prediction_limit;
    measurements = Measurements();
    next_inference = timing::now();
    running = true;
    xil_printf(
        "OK infer-imu %s %s\r\n",
        network_type_name(network),
        network_name(network)
    );
    return XST_SUCCESS;
}

static void print_measurements(void)
{
    xil_printf(
        "TIMING network %s %s\r\n",
        network_type_name(network),
        network_name(network)
    );
    timing::print_header();
    timing::print("sample-interval", sampler::interval);
    timing::print("window", measurements.window);
    timing::print("prepare", measurements.prepare);
    timing::print("transfer", measurements.transfer);
    timing::print("inference", measurements.inference);
    timing::print("output", measurements.output);
    timing::print("total", measurements.total);
    timing::print("newest-sample-to-output", measurements.response);
}

static void stop(void)
{
    running = false;
    sampler::stop();
    sampler::print_counters();
}

static int infer_newest_window(Measurements *results)
{
    inference::StepTimes times;
    const XTime start_time = timing::now();
    const XTime sample_time =
        sampler::copy_newest(inference::window, APP_CNN_INPUT_SAMPLES);
    const XTime copied = timing::now();
    if (inference::run(network, sample_time, &times) != XST_SUCCESS) {
        return XST_FAILURE;
    }
    const XTime end_time = timing::now();

    timing::add(&results->window, copied - start_time);
    timing::add(&results->prepare, times.prepare);
    timing::add(&results->transfer, times.transfer);
    timing::add(&results->inference, times.inference);
    timing::add(&results->output, times.output);
    timing::add(&results->total, end_time - start_time);
    timing::add(&results->response, end_time - sample_time);
    return XST_SUCCESS;
}

static void service(char *line, size_t capacity)
{
    if (uart::has_pending_input()) {
        const int line_status = uart::read_line(line, capacity);
        if (line_status < 0) {
            xil_printf("ERROR command line too long\r\n");
        } else if (uart::command_equals(line, "STOP")) {
            stop();
            xil_printf("OK STOP\r\n");
            return;
        } else if (line[0] != '\0') {
            xil_printf("ERROR send STOP before another command\r\n");
        }
    }

    if (sampler::total < APP_CNN_INPUT_SAMPLES ||
        timing::now() < next_inference) {
        return;
    }
    const int status = infer_newest_window(&measurements);
    do {
        next_inference += LIVE_INFERENCE_INTERVAL_COUNTS;
    } while (next_inference < timing::now());

    if (predictions_left > 0U) {
        --predictions_left;
        if (predictions_left == 0U || status != XST_SUCCESS) {
            stop();
            print_measurements();
            xil_printf("%s TIMING\r\n",
                       status == XST_SUCCESS ? "OK" : "ERROR");
        }
    }
}

// Times only the swap between the CNN and the SNN, without inference. The IMU keeps
// sampling, which shows that a swap does not lose samples.
//   dfx-transfer: sending the partial bitstream
//   dfx-isolated: the whole swap, from stopping the old network until the new one is
//                 connected and out of reset
static void measure_swaps(Network selected_network, u32 count)
{
    timing::Statistic transfer = {};
    timing::Statistic isolated = {};
    Network swap_network = selected_network;

    int status = start_sampling(selected_network);
    for (u32 swap = 0; swap < count && status == XST_SUCCESS; ++swap) {
        swap_network = other_model(swap_network);
        status = dfx::configure_network(swap_network);
        if (status == XST_SUCCESS) {
            timing::add(&transfer, dfx::last_load.transfer);
            timing::add(&isolated, dfx::last_load.isolated);
        }
    }
    sampler::stop();
    if (status == XST_SUCCESS) {
        status = dfx::configure_network(selected_network);
    }

    timing::print_header();
    timing::print("dfx-transfer", transfer);
    timing::print("dfx-isolated", isolated);
    timing::print("sample-interval", sampler::interval);
    sampler::print_counters();
    xil_printf("%s TIMING DFX\r\n", status == XST_SUCCESS ? "OK" : "ERROR");
}

}  // namespace live
