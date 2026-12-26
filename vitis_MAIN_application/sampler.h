#pragma once

#include "app_config.h"
#include "timing.h"

#include "xil_exception.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "xinterrupt_wrap.h"
#include "xscutimer.h"
#include "xstatus.h"

// Reads the newest IMU sample from the BRAM at a fixed 104 Hz.
//
// The networks assume that samples are equally spaced in time, so the time base
// must never stop or stretch:
//   - The PL updates the BRAM at the same rate. start() waits for an update and then
//     reads halfway between two updates, so none is read twice or skipped.
//   - A hardware timer interrupt takes the samples. Inference and UART output run
//     in the main loop and cannot delay them.
//   - If no new sample has arrived, the previous one is repeated. Waiting for a new
//     one would stall the program and shift every later sample in the window, while a
//     repeated sample only holds the signal for 9.6 ms. After an 8 Hz low-pass filter
//     the signal hardly changes in that time.
//   - If the interrupt itself is late by one or more periods, the lost periods are
//     filled with the previous sample.
// Both cases are counted and reported, so no sample is dropped silently.
namespace sampler {

// Longer than a window, so that a window can be copied while sampling continues.
#define SAMPLER_RING_SAMPLES 512U
#define SAMPLER_PERIOD_COUNTS (COUNTS_PER_SECOND / IMU_SAMPLE_RATE_HZ)
// Samples to discard after an IMU filter is loaded, because it starts from zero.
// The 31-tap FIR has settled after 31 samples. The IIR step response is then
// within 0.01 %.
#define SAMPLER_WARMUP_SAMPLES 32U

static_assert(COUNTS_PER_SECOND % IMU_SAMPLE_RATE_HZ == 0U,
              "the sampling period must be a whole number of timer counts");
static_assert(SAMPLER_RING_SAMPLES >= 2U * APP_CNN_INPUT_SAMPLES,
              "the sample ring must be longer than two windows");

static XScuTimer timer;
static volatile s32 ring[SAMPLER_RING_SAMPLES][SNN_INPUT_CHANNELS];
static volatile u32 total = 0;
static volatile u32 repeated = 0;
static volatile u32 missed = 0;
static volatile u32 discard_remaining = 0;
static volatile XTime newest_time = 0;
static s32 previous[SNN_INPUT_CHANNELS];
static bool has_previous = false;
static XTime scheduled = 0;
static XTime previous_interrupt = 0;
static timing::Statistic interval;

static s32 read_channel(u32 channel)
{
    return (s32)Xil_In32(
        BRAM_BASEADDR + IMU_SAMPLE_BUFFER_OFFSET + channel * sizeof(u32)
    );
}

static void store_previous(XTime time)
{
    if (discard_remaining > 0U) {
        --discard_remaining;
        return;
    }
    const u32 index = total % SAMPLER_RING_SAMPLES;
    for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        ring[index][channel] = previous[channel];
    }
    newest_time = time;
    ++total;
}

static void handle_interrupt(void *)
{
    XScuTimer_ClearInterruptStatus(&timer);
    const XTime time = timing::now();

    if (previous_interrupt == 0U) {
        scheduled = time;
    } else {
        timing::add(&interval, time - previous_interrupt);
        scheduled += SAMPLER_PERIOD_COUNTS;
        while ((s64)(time - scheduled) >= (s64)SAMPLER_PERIOD_COUNTS) {
            store_previous(scheduled);
            ++missed;
            scheduled += SAMPLER_PERIOD_COUNTS;
        }
    }
    previous_interrupt = time;

    bool changed = !has_previous;
    for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        const s32 value = read_channel(channel);
        changed = changed || value != previous[channel];
        previous[channel] = value;
    }
    has_previous = true;
    if (!changed) {
        ++repeated;
    }
    store_previous(time);
}

static int initialize(void)
{
    XScuTimer_Config *config = XScuTimer_LookupConfig(XPAR_XSCUTIMER_0_BASEADDR);
    if (config == NULL ||
        XScuTimer_CfgInitialize(&timer, config, config->BaseAddr) !=
            XST_SUCCESS) {
        return XST_FAILURE;
    }
    XScuTimer_SetPrescaler(&timer, 0U);
    XScuTimer_EnableAutoReload(&timer);
    XScuTimer_LoadTimer(&timer, SAMPLER_PERIOD_COUNTS - 1U);
    XScuTimer_ClearInterruptStatus(&timer);
    if (XSetupInterruptSystem(
            &timer,
            (void *)handle_interrupt,
            config->IntrId,
            config->IntrParent,
            XINTERRUPT_DEFAULT_PRIORITY) != XST_SUCCESS) {
        return XST_FAILURE;
    }
    XScuTimer_EnableInterrupt(&timer);
    return XST_SUCCESS;
}

static void stop(void)
{
    XScuTimer_Stop(&timer);
}

static void wait(u32 milliseconds)
{
    const XTime start_time = timing::now();
    while (timing::now() - start_time <
           (XTime)milliseconds * (COUNTS_PER_SECOND / 1000U)) {
    }
}

// Waits for a new sample in the BRAM, but at most two periods.
static void wait_for_update(void)
{
    const XTime start_time = timing::now();
    const s32 first = read_channel(0U);
    const s32 last = read_channel(SNN_INPUT_CHANNELS - 1U);
    while (read_channel(0U) == first &&
           read_channel(SNN_INPUT_CHANNELS - 1U) == last &&
           timing::now() - start_time < 2U * (XTime)SAMPLER_PERIOD_COUNTS) {
    }
}

static void start(u32 samples_to_discard)
{
    stop();
    XScuTimer_ClearInterruptStatus(&timer);
    total = 0;
    repeated = 0;
    missed = 0;
    discard_remaining = samples_to_discard;
    newest_time = 0;
    has_previous = false;
    previous_interrupt = 0;
    timing::reset(&interval);
    // The first interrupt comes after half a period, the others at full periods.
    XScuTimer_LoadTimer(&timer, SAMPLER_PERIOD_COUNTS - 1U);
    XScuTimer_WriteReg(
        timer.Config.BaseAddr,
        XSCUTIMER_COUNTER_OFFSET,
        SAMPLER_PERIOD_COUNTS / 2U
    );
    wait_for_update();
    XScuTimer_Start(&timer);
}

static float to_float(s32 fixed_value)
{
    return static_cast<float>(fixed_value) /
        static_cast<float>(1 << IMU_DATA_FRACTIONAL_BITS);
}

// Copies the newest samples in time order and returns the time of the last one.
static XTime copy_newest(float *samples, u32 count)
{
    u32 end;
    XTime time;
    do {
        end = total;
        time = newest_time;
    } while (end != total);

    for (u32 sample = 0; sample < count; ++sample) {
        const u32 index = (end - count + sample) % SAMPLER_RING_SAMPLES;
        for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
            samples[sample * SNN_INPUT_CHANNELS + channel] =
                to_float(ring[index][channel]);
        }
    }
    return time;
}

static void print_counters(void)
{
    xil_printf(
        "SAMPLES total=%d repeated=%d missed=%d\r\n",
        (int)total,
        (int)repeated,
        (int)missed
    );
}

// Shows that the timer and the BRAM updates have the same period, and that periods
// lost on purpose are counted and filled.
static void run_test(void)
{
    static const u32 blocked_ms = 50U;
    timing::Statistic source;
    s32 last[SNN_INPUT_CHANNELS];
    XTime last_update = 0;

    stop();
    timing::reset(&source);
    for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
        last[channel] = read_channel(channel);
    }
    const XTime start_time = timing::now();
    while (timing::now() - start_time < 4U * (XTime)COUNTS_PER_SECOND) {
        bool changed = false;
        for (u32 channel = 0; channel < SNN_INPUT_CHANNELS; ++channel) {
            const s32 value = read_channel(channel);
            changed = changed || value != last[channel];
            last[channel] = value;
        }
        const XTime time = timing::now();
        // The six channels of one sample arrive within a millisecond.
        if (changed && time - last_update > COUNTS_PER_SECOND / 1000U) {
            if (last_update != 0U) {
                timing::add(&source, time - last_update);
            }
            last_update = time;
        }
    }

    start(0U);
    wait(2000U);
    const timing::Statistic undisturbed = interval;
    const u32 before = missed;
    Xil_ExceptionDisable();
    wait(blocked_ms);
    Xil_ExceptionEnable();
    wait(500U);
    stop();

    timing::print_header();
    timing::print("bram-update-interval", source);
    timing::print("sample-interval", undisturbed);
    xil_printf(
        "SAMPLE TEST missed_before=%d interrupts_blocked_ms=%d missed_after=%d\r\n",
        (int)before,
        (int)blocked_ms,
        (int)missed
    );
    print_counters();
    xil_printf("OK SAMPLE TEST\r\n");
}

}  // namespace sampler
