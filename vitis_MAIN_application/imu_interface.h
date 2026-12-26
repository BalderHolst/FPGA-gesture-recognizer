#pragma once

#include "app_config.h"
#include "dfx_loader.h"
#include "sampler.h"
#include "uart_interface.h"

#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"

namespace imu {

static bool printing = false;
static u32 printed = 0;

static bool is_printing(void)
{
    return printing;
}

static int handle_command(const char *line)
{
    if (uart::command_equals(line, "IMU STOP")) {
        if (printing) {
            sampler::stop();
            sampler::print_counters();
        }
        printing = false;
        xil_printf("OK IMU STOP\r\n");
        return 1;
    }

    const ImuFilter filter = uart::parse_imu_command(line);
    if (filter == ImuFilter::none) {
        return 0;
    }
    printing = false;
    sampler::stop();
    const bool filter_changes = filter != dfx::loaded_imu_filter;
    if (dfx::configure_imu_filter(filter) != XST_SUCCESS) {
        xil_printf(
            "ERROR failed to load IMU %s filter\r\n",
            imu_filter_name(filter)
        );
        return 1;
    }

    printed = 0;
    printing = true;
    xil_printf("OK IMU %s\r\n", imu_filter_name(filter));
    sampler::start(filter_changes ? SAMPLER_WARMUP_SAMPLES : 0U);
    return 1;
}

static void print_sample(void)
{
    const u32 index = printed % SAMPLER_RING_SAMPLES;
    for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        xil_printf(
            channel == 0U ? "%d" : " %d",
            static_cast<int>(sampler::to_float(sampler::ring[index][channel]))
        );
    }
    xil_printf("\r\n");
    ++printed;
}

static void print_bram_words(const char *label)
{
    xil_printf("%s", label);
    for (u32 word = 0; word < 6U; ++word) {
        xil_printf(
            " %08x",
            Xil_In32(
                BRAM_BASEADDR +
                IMU_SAMPLE_BUFFER_OFFSET +
                word * sizeof(u32)
            )
        );
    }
    xil_printf("\r\n");
}

static void run_bram_test(void)
{
    static const u32 sentinels[6] = {
        0xa0000000U,
        0xa1111111U,
        0xa2222222U,
        0xa3333333U,
        0xa4444444U,
        0xa5555555U
    };

    printing = false;
    sampler::stop();
    for (u32 word = 0; word < 6U; ++word) {
        Xil_Out32(
            BRAM_BASEADDR +
                IMU_SAMPLE_BUFFER_OFFSET +
                word * sizeof(u32),
            sentinels[word]
        );
    }

    print_bram_words("BRAM TEST immediate");
    sampler::wait(1U);
    print_bram_words("BRAM TEST after 1ms");
    sampler::wait(20U);
    print_bram_words("BRAM TEST after 21ms");
    sampler::wait(100U);
    print_bram_words("BRAM TEST final");
    xil_printf("OK BRAM TEST\r\n");
}

static void service(char *line, size_t capacity)
{
    if (uart::has_pending_input()) {
        const int line_status = uart::read_line(line, capacity);
        if (line_status < 0) {
            xil_printf("ERROR command line too long\r\n");
        } else if (uart::command_equals(line, "BRAM TEST")) {
            run_bram_test();
        } else if (line[0] != '\0' && !handle_command(line)) {
            xil_printf("ERROR send IMU STOP before another command\r\n");
        }
    }

    if (!printing || printed == sampler::total) {
        return;
    }
    if (sampler::total - printed > SAMPLER_RING_SAMPLES) {
        xil_printf("ERROR UART output fell behind the IMU\r\n");
        printed = sampler::total;
        return;
    }
    print_sample();
}

}  // namespace imu
