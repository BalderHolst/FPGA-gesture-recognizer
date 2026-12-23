#pragma once

#include "app_config.h"
#include "cnn_inference.h"
#include "dfx_loader.h"
#include "imu_interface.h"
#include "snn_inference.h"
#include "uart_interface.h"

#include "xil_printf.h"
#include "xstatus.h"
#include "xiltimer.h"

namespace live {

#define LIVE_INFERENCE_INTERVAL_COUNTS (COUNTS_PER_SECOND / 10U)

static float sample_ring[
    APP_CNN_INPUT_SAMPLES * SNN_INPUT_CHANNELS
];
static u32 write_index = 0;
static u32 sample_count = 0;
static Network network = Network::none;
static bool running = false;
static XTime next_sample;
static XTime next_inference;
static u32 sample_fractional_remainder = 0;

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

static int start(Network selected_network)
{
    const ImuFilter filter = imu_filter_for_network(selected_network);
    if (selected_network == Network::none || filter == ImuFilter::none) {
        return XST_FAILURE;
    }
    if (dfx::configure_imu_filter(filter) != XST_SUCCESS ||
        dfx::configure_network(selected_network) != XST_SUCCESS) {
        return XST_FAILURE;
    }

    network = selected_network;
    write_index = 0;
    sample_count = 0;
    sample_fractional_remainder = 0;
    XTime_GetTime(&next_sample);
    next_inference = next_sample + LIVE_INFERENCE_INTERVAL_COUNTS;
    running = true;
    xil_printf(
        "OK infer-imu %s %s\r\n",
        network_type_name(network),
        network_name(network)
    );
    return XST_SUCCESS;
}

static void stop(void)
{
    running = false;
    xil_printf("OK STOP\r\n");
}

static void advance_sample_time(void)
{
    next_sample += COUNTS_PER_SECOND / IMU_SAMPLE_RATE_HZ;
    sample_fractional_remainder +=
        (u32)(COUNTS_PER_SECOND % IMU_SAMPLE_RATE_HZ);
    if (sample_fractional_remainder >= IMU_SAMPLE_RATE_HZ) {
        ++next_sample;
        sample_fractional_remainder -= IMU_SAMPLE_RATE_HZ;
    }
}

static void capture_sample(void)
{
    float sample[SNN_INPUT_CHANNELS];
    imu::read_sample(sample);
    for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        sample_ring[
            write_index * SNN_INPUT_CHANNELS + channel
        ] = sample[channel];
    }
    write_index = (write_index + 1U) % APP_CNN_INPUT_SAMPLES;
    if (sample_count < APP_CNN_INPUT_SAMPLES) {
        ++sample_count;
    }
    advance_sample_time();
}

static u32 oldest_sample_index(u32 required_samples)
{
    if (sample_count < APP_CNN_INPUT_SAMPLES) {
        return sample_count - required_samples;
    }
    return (write_index + APP_CNN_INPUT_SAMPLES - required_samples) %
           APP_CNN_INPUT_SAMPLES;
}

static void copy_cnn_window(void)
{
    const u32 oldest = oldest_sample_index(APP_CNN_INPUT_SAMPLES);
    for (u32 sample = 0; sample < APP_CNN_INPUT_SAMPLES; ++sample) {
        const u32 ring_index =
            (oldest + sample) % APP_CNN_INPUT_SAMPLES;
        const u32 base = ring_index * SNN_INPUT_CHANNELS;
        cnn::store_sample(
            network,
            sample,
            0,
            sample_ring[base]
        );
        cnn::store_sample(
            network,
            sample,
            1,
            sample_ring[base + 1U]
        );
        cnn::store_sample(
            network,
            sample,
            2,
            sample_ring[base + 4U]
        );
    }
}

static void copy_snn_window(void)
{
    const u32 oldest = oldest_sample_index(SNN_INPUT_SAMPLES);
    for (u32 sample = 0; sample < SNN_INPUT_SAMPLES; ++sample) {
        const u32 ring_index =
            (oldest + sample) % APP_CNN_INPUT_SAMPLES;
        const u32 base = ring_index * SNN_INPUT_CHANNELS;
        for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
            snn::store_sample(
                sample,
                channel,
                sample_ring[base + channel]
            );
        }
    }
}

static void infer_window(void)
{
    const u32 required_samples =
        is_snn(network) ? SNN_INPUT_SAMPLES : APP_CNN_INPUT_SAMPLES;
    if (sample_count < required_samples) {
        return;
    }

    if (is_snn(network)) {
        copy_snn_window();
        snn::infer(network, true);
    } else {
        copy_cnn_window();
        if (cnn::infer(network) != XST_SUCCESS) {
            xil_printf(
                "ERROR live CNN inference failed or returned invalid output\r\n"
            );
        }
    }
}

static void service(char *line, size_t capacity)
{
    if (uart::has_pending_input()) {
        const int line_status = uart::read_line(line, capacity);
        if (line_status < 0) {
            xil_printf("ERROR command line too long\r\n");
        } else if (uart::command_equals(line, "STOP")) {
            stop();
            return;
        } else if (line[0] != '\0') {
            xil_printf("ERROR send STOP before another command\r\n");
        }
    }

    XTime now;
    XTime_GetTime(&now);
    if (now >= next_sample) {
        capture_sample();
        XTime_GetTime(&now);
    }
    if (now >= next_inference) {
        infer_window();
        XTime_GetTime(&next_inference);
        next_inference += LIVE_INFERENCE_INTERVAL_COUNTS;
    }
}

}  // namespace live
