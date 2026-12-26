#pragma once

#include "xil_printf.h"
#include "xil_types.h"
#include "xiltimer.h"

#include <math.h>

// Timestamps come from the 64-bit global timer, which runs at COUNTS_PER_SECOND.
namespace timing {

struct Statistic {
    u32 count;
    XTime minimum;
    XTime maximum;
    // Sums relative to the first value. They are integers, so that an interrupt
    // handler can add values without using the floating-point unit.
    XTime reference;
    s64 sum;
    u64 sum_of_squares;
};

static XTime boot_time = 0;
// The macro expands to "a/b" without parentheses, so do not divide by it directly.
static const double counts_per_second = (double)(COUNTS_PER_SECOND);

static XTime now(void)
{
    XTime time;
    XTime_GetTime(&time);
    return time;
}

static u32 milliseconds_since_boot(XTime time)
{
    return (u32)((time - boot_time) / (COUNTS_PER_SECOND / 1000U));
}

static void reset(Statistic *statistic)
{
    *statistic = Statistic();
}

static void add(Statistic *statistic, XTime value)
{
    if (statistic->count == 0U) {
        statistic->reference = value;
        statistic->minimum = value;
        statistic->maximum = value;
    }
    if (value < statistic->minimum) {
        statistic->minimum = value;
    }
    if (value > statistic->maximum) {
        statistic->maximum = value;
    }
    const s64 difference = (s64)(value - statistic->reference);
    statistic->sum += difference;
    statistic->sum_of_squares += (u64)(difference * difference);
    ++statistic->count;
}

static void print_microseconds(double counts)
{
    const u32 hundredths = (u32)(
        counts * 100000000.0 / counts_per_second + 0.5
    );
    xil_printf(" %d.%02d", (int)(hundredths / 100U), (int)(hundredths % 100U));
}

static void print_header(void)
{
    xil_printf("TIMING step n mean_us std_us min_us max_us\r\n");
}

static void print(const char *name, const Statistic &statistic)
{
    if (statistic.count == 0U) {
        return;
    }
    const double count = (double)statistic.count;
    const double sum = (double)statistic.sum;
    double variance = 0.0;
    if (statistic.count > 1U) {
        variance = ((double)statistic.sum_of_squares - sum * sum / count) /
            (count - 1.0);
    }
    xil_printf("TIMING %s %d", name, (int)statistic.count);
    print_microseconds((double)statistic.reference + sum / count);
    print_microseconds(variance > 0.0 ? sqrt(variance) : 0.0);
    print_microseconds((double)statistic.minimum);
    print_microseconds((double)statistic.maximum);
    xil_printf("\r\n");
}

}  // namespace timing
