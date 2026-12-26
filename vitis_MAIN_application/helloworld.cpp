#include "app_config.h"
#include "dfx_loader.h"
#include "imu_interface.h"
#include "inference.h"
#include "live_inference.h"
#include "sampler.h"
#include "timing.h"
#include "uart_interface.h"

#include "xil_cache.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"
#include "xiltimer.h"

#include <math.h>

static Network active_network = Network::cnn_raw;

int main(void)
{
    if (XilSleepTimer_Init(&TimerInst) != XST_SUCCESS) {
        xil_printf("ERROR timer initialization failed\r\n");
        return XST_FAILURE;
    }
    TimerInst.XTimer_ModifyInterval(&TimerInst, 1, XTIMER_DELAY_USEC);
    timing::boot_time = timing::now();
    Xil_DCacheDisable();
    Xil_Out32(XPAR_XGPIO_0_BASEADDR + DFX_GPIO_TRI_OFFSET, 0x0U);
    Xil_Out32(
        XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET,
        DFX_NETWORK_RESET_RELEASED_MASK | IMU_READER_ENABLE_MASK
    );
    if (sampler::initialize() != XST_SUCCESS) {
        xil_printf("ERROR sample timer initialization failed\r\n");
        return XST_FAILURE;
    }
    xil_printf(
        "UART ready; send ping, CNN/SNN RAW|FIR|IIR, "
        "IMU RAW|FIR|IIR|STOP, infer-imu, STOP, BRAM TEST, SAMPLE TEST, "
        "TIMING [n], TIMING DFX [n], or infer-upload\r\n"
    );

    for (;;) {
        char line[UART_LINE_CAPACITY];

        if (live::is_running()) {
            live::service(line, sizeof(line));
            continue;
        }
        if (imu::is_printing()) {
            imu::service(line, sizeof(line));
            continue;
        }

        const int line_status = uart::read_line(line, sizeof(line));
        if (line_status < 0) {
            xil_printf("ERROR command line too long\r\n");
            continue;
        }
        if (line[0] == '\0') {
            continue;
        }
        if (uart::command_equals(line, "ping")) {
            xil_printf("pong!\r\n");
            continue;
        }
        if (uart::command_equals(line, "BRAM TEST")) {
            imu::run_bram_test();
            continue;
        }
        if (uart::command_equals(line, "SAMPLE TEST")) {
            sampler::run_test();
            continue;
        }
        u32 count;
        if (uart::parse_count_command(line, "TIMING DFX", 20U, 1000U, &count)) {
            live::measure_swaps(active_network, count);
            continue;
        }
        if (uart::parse_count_command(line, "TIMING", 100U, 10000U, &count)) {
            if (live::start(active_network, count) != XST_SUCCESS) {
                xil_printf("ERROR failed to start timing\r\n");
            }
            continue;
        }
        if (uart::command_equals(line, "infer-imu")) {
            if (live::start(active_network, 0U) != XST_SUCCESS) {
                xil_printf("ERROR failed to start live inference\r\n");
            }
            continue;
        }
        if (imu::handle_command(line)) {
            continue;
        }

        const Network requested_network = uart::parse_network_command(line);
        if (requested_network != Network::none) {
            if (dfx::configure_network(requested_network) != XST_SUCCESS) {
                xil_printf("ERROR failed to load %s %s\r\n",
                           network_type_name(requested_network),
                           network_name(requested_network));
                continue;
            }
            active_network = requested_network;
            xil_printf("OK %s %s\r\n",
                       network_type_name(active_network),
                       network_name(active_network));
            continue;
        }

        const u32 input_samples = network_input_samples(active_network);
        const u32 input_channels = network_input_channels(active_network);
        const int header_status =
            uart::parse_upload_header(line, input_samples);
        if (header_status == 0) {
            xil_printf("ERROR expected infer-upload <sample-count>\r\n");
            continue;
        }
        if (header_status < 0) {
            xil_printf("ERROR sample-count must be %d\r\n",
                       (int)input_samples);
            continue;
        }

        xil_printf("READY %d %d f32le\r\n",
                   (int)input_samples,
                   (int)input_channels);
        int invalid_sample = -1;
        for (u32 sample_index = 0;
             sample_index < input_samples;
             ++sample_index) {
            float sample[SNN_INPUT_CHANNELS];
            for (u32 channel = 0; channel < input_channels; ++channel) {
                sample[channel] = uart::read_float32_le();
                if (!isfinite(sample[channel]) && invalid_sample < 0) {
                    invalid_sample = (int)sample_index;
                }
            }
            if (invalid_sample >= 0) {
                continue;
            }
            for (u32 channel = 0; channel < input_channels; ++channel) {
                inference::window[sample_index * input_channels + channel] =
                    sample[channel];
            }
        }
        if (invalid_sample >= 0) {
            xil_printf(
                "ERROR invalid binary sample at index %d; expected %d finite f32le values\r\n",
                invalid_sample,
                (int)input_channels);
            continue;
        }

        xil_printf("OK upload-complete\r\n");
        inference::StepTimes times;
        inference::run(active_network, timing::now(), &times);
    }
}
