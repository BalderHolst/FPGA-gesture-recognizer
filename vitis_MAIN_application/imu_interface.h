#pragma once

#include "app_config.h"
#include "dfx_loader.h"
#include "uart_interface.h"

#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"
#include "xiltimer.h"

namespace imu {

static bool printing = false;
static XTime next_sample;
static u32 sample_fractional_remainder = 0;

static bool is_printing(void)
{
    return printing;
}

static void read_sample(float sample[SNN_INPUT_CHANNELS])
{
    for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        const s32 fixed_value = static_cast<s32>(
            Xil_In32(
                BRAM_BASEADDR +
                IMU_SAMPLE_BUFFER_OFFSET +
                channel * sizeof(u32)
            )
        );
        sample[channel] = static_cast<float>(fixed_value) /
            static_cast<float>(1 << IMU_DATA_FRACTIONAL_BITS);
    }
}

static int handle_command(const char *line)
{
    if (uart::command_equals(line, "IMU STOP")) {
        printing = false;
        xil_printf("OK IMU STOP\r\n");
        return 1;
    }

    const ImuFilter filter = uart::parse_imu_command(line);
    if (filter == ImuFilter::none) {
        return 0;
    }
    printing = false;
    if (dfx::configure_imu_filter(filter) != XST_SUCCESS) {
        xil_printf(
            "ERROR failed to load IMU %s filter\r\n",
            imu_filter_name(filter)
        );
        return 1;
    }

    XTime_GetTime(&next_sample);
    sample_fractional_remainder = 0;
    printing = true;
    xil_printf("OK IMU %s\r\n", imu_filter_name(filter));
    return 1;
}

static void print_sample(void)
{
    float sample[SNN_INPUT_CHANNELS];
    read_sample(sample);

    xil_printf(
        "%d %d %d %d %d %d\r\n",
        static_cast<int>(sample[0]),
        static_cast<int>(sample[1]),
        static_cast<int>(sample[2]),
        static_cast<int>(sample[3]),
        static_cast<int>(sample[4]),
        static_cast<int>(sample[5])
    );

    next_sample += COUNTS_PER_SECOND / IMU_SAMPLE_RATE_HZ;
    sample_fractional_remainder +=
        (u32)(COUNTS_PER_SECOND % IMU_SAMPLE_RATE_HZ);
    if (sample_fractional_remainder >= IMU_SAMPLE_RATE_HZ) {
        ++next_sample;
        sample_fractional_remainder -= IMU_SAMPLE_RATE_HZ;
    }
}

static void wait_for_time(XTime counts)
{
    XTime now;
    XTime start;

    XTime_GetTime(&start);
    do {
        XTime_GetTime(&now);
    } while (now - start < counts);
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
    for (u32 word = 0; word < 6U; ++word) {
        Xil_Out32(
            BRAM_BASEADDR +
                IMU_SAMPLE_BUFFER_OFFSET +
                word * sizeof(u32),
            sentinels[word]
        );
    }

    print_bram_words("BRAM TEST immediate");
    wait_for_time(COUNTS_PER_SECOND / 1000U);
    print_bram_words("BRAM TEST after 1ms");
    wait_for_time(COUNTS_PER_SECOND / 50U);
    print_bram_words("BRAM TEST after 21ms");
    wait_for_time(COUNTS_PER_SECOND / 10U);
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

    XTime now;
    XTime_GetTime(&now);
    if (printing && now >= next_sample) {
        print_sample();
    }
}

}  // namespace imu
