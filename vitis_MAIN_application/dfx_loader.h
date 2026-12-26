#pragma once

#include "app_config.h"
#include "timing.h"
#include "uart_interface.h"

#include "xdevcfg.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "xstatus.h"

#include <stdio.h>

#include "partial_bitstreams/cnn_raw.h"
#include "partial_bitstreams/cnn_fir.h"
#include "partial_bitstreams/cnn_iir.h"
#include "partial_bitstreams/snn_raw.h"
#include "partial_bitstreams/snn_fir.h"
#include "partial_bitstreams/snn_iir.h"
#include "partial_bitstreams/many_none.h"
#include "partial_bitstreams/many_fir.h"
#include "partial_bitstreams/many_iir.h"

#define PCAP_LAST_TRANSFER 1U

static_assert(sizeof(float) == sizeof(u32), "binary upload requires 32-bit float");
static_assert(sizeof(cnn_raw_bit) % sizeof(u32) == 0,
              "CNN RAW partial bitstream must contain complete 32-bit words");
static_assert(sizeof(cnn_fir_bit) % sizeof(u32) == 0,
              "CNN FIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(cnn_iir_bit) % sizeof(u32) == 0,
              "CNN IIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(snn_raw_bit) % sizeof(u32) == 0,
              "SNN RAW partial bitstream must contain complete 32-bit words");
static_assert(sizeof(snn_fir_bit) % sizeof(u32) == 0,
              "SNN FIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(snn_iir_bit) % sizeof(u32) == 0,
              "SNN IIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(many_none_bit) % sizeof(u32) == 0,
              "MANY NONE partial bitstream must contain complete 32-bit words");
static_assert(sizeof(many_fir_bit) % sizeof(u32) == 0,
              "MANY FIR partial bitstream must contain complete 32-bit words");
static_assert(sizeof(many_iir_bit) % sizeof(u32) == 0,
              "MANY IIR partial bitstream must contain complete 32-bit words");

namespace dfx {

// Times of the last partial bitstream load.
struct LoadTimes {
    XTime start;     // the previous module is stopped
    XTime transfer;  // sending the bitstream until the device reports DONE
    XTime isolated;  // reset and decoupling, transfer, and release
};

static LoadTimes last_load = {};
static XDcfg devcfg;
static Network loaded_network = Network::none;
static ImuFilter loaded_imu_filter = ImuFilter::raw;

static void set_gpio_output(u32 mask, bool asserted)
{
    const UINTPTR data_address =
        XPAR_XGPIO_0_BASEADDR + DFX_GPIO_DATA_OFFSET;
    const u32 current = Xil_In32(data_address);
    Xil_Out32(
        data_address,
        asserted ? current | mask : current & ~mask
    );
}

static int load_partial_bitstream(
    u32 decouple_mask,
    const unsigned char *bitstream,
    unsigned int bitstream_length,
    const char *description)
{
    XDcfg_Config *config;
    u32 timeout;
    u32 interrupt_status;

    // Print first, so that the UART does not add to the measured time.
    xil_printf("Loading %s partial bitstream\r\n", description);
    uart::wait_until_sent();

    last_load.start = timing::now();
    if (decouple_mask == DFX_NETWORK_DECOUPLE_MASK) {
        set_gpio_output(DFX_NETWORK_RESET_RELEASED_MASK, false);
    }
    set_gpio_output(decouple_mask, true);

    config = XDcfg_LookupConfig(XPAR_XDEVCFG_0_BASEADDR);
    if (config == NULL ||
        XDcfg_CfgInitialize(&devcfg, config, config->BaseAddr) != XST_SUCCESS) {
        return XST_FAILURE;
    }

    XDcfg_SelectPcapInterface(&devcfg);
    XDcfg_EnablePCAP(&devcfg);
    XDcfg_IntrClear(&devcfg, XDCFG_IXR_ALL_MASK);

    // The data cache is disabled in main(), so the bitstream is already in memory.
    // A cache flush would block the sample interrupt for several milliseconds.
    const XTime transfer_start = timing::now();
    if (XDcfg_Transfer(
            &devcfg,
            (void *)((UINTPTR)bitstream | PCAP_LAST_TRANSFER),
            bitstream_length / sizeof(u32),
            (void *)(XDCFG_DMA_INVALID_ADDRESS | PCAP_LAST_TRANSFER),
            0U,
            XDCFG_NON_SECURE_PCAP_WRITE) != XST_SUCCESS) {
        return XST_FAILURE;
    }

    for (timeout = 0; timeout < NETWORK_TIMEOUT_POLLS; ++timeout) {
        interrupt_status = XDcfg_IntrGetStatus(&devcfg);
        if (interrupt_status & XDCFG_IXR_ERROR_FLAGS_MASK) {
            return XST_FAILURE;
        }
        if (interrupt_status & XDCFG_IXR_D_P_DONE_MASK) {
            last_load.transfer = timing::now() - transfer_start;
            if (decouple_mask == DFX_NETWORK_DECOUPLE_MASK) {
                set_gpio_output(DFX_NETWORK_RESET_RELEASED_MASK, true);
            }
            for (volatile u32 settle = 0; settle < 10000U; ++settle) {
            }
            set_gpio_output(decouple_mask, false);
            last_load.isolated = timing::now() - last_load.start;
            xil_printf("DFX %s bytes %d transfer_us",
                       description, (int)bitstream_length);
            timing::print_microseconds((double)last_load.transfer);
            xil_printf(" isolated_us");
            timing::print_microseconds((double)last_load.isolated);
            xil_printf("\r\n");
            return XST_SUCCESS;
        }
    }

    return XST_FAILURE;
}

static int configure_network(Network network)
{
    const unsigned char *bitstream;
    unsigned int bitstream_length;

    if (loaded_network == network) {
        return XST_SUCCESS;
    }

    if (loaded_network != Network::none) {
        for (u32 timeout = 0; timeout < NETWORK_TIMEOUT_POLLS; ++timeout) {
            if (Xil_In32(
                    NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET
                ) & 0x04U) {
                break;
            }
            if (timeout + 1U == NETWORK_TIMEOUT_POLLS) {
                return XST_FAILURE;
            }
        }
    }

    switch (network) {
        case Network::cnn_raw:
            bitstream = cnn_raw_bit;
            bitstream_length = cnn_raw_bit_len;
            break;
        case Network::cnn_fir:
            bitstream = cnn_fir_bit;
            bitstream_length = cnn_fir_bit_len;
            break;
        case Network::cnn_iir:
            bitstream = cnn_iir_bit;
            bitstream_length = cnn_iir_bit_len;
            break;
        case Network::snn_raw:
            bitstream = snn_raw_bit;
            bitstream_length = snn_raw_bit_len;
            break;
        case Network::snn_fir:
            bitstream = snn_fir_bit;
            bitstream_length = snn_fir_bit_len;
            break;
        case Network::snn_iir:
            bitstream = snn_iir_bit;
            bitstream_length = snn_iir_bit_len;
            break;
        case Network::none:
            return XST_FAILURE;
    }

    char description[16];
    snprintf(
        description,
        sizeof(description),
        "%s %s",
        network_type_name(network),
        network_name(network)
    );
    loaded_network = Network::none;
    if (load_partial_bitstream(
            DFX_NETWORK_DECOUPLE_MASK,
            bitstream,
            bitstream_length,
            description) != XST_SUCCESS) {
        return XST_FAILURE;
    }
    loaded_network = network;
    return XST_SUCCESS;
}

static int configure_imu_filter(ImuFilter filter)
{
    const unsigned char *bitstream;
    unsigned int bitstream_length;

    if (loaded_imu_filter == filter) {
        return XST_SUCCESS;
    }
    switch (filter) {
        case ImuFilter::raw:
            bitstream = many_none_bit;
            bitstream_length = many_none_bit_len;
            break;
        case ImuFilter::fir:
            bitstream = many_fir_bit;
            bitstream_length = many_fir_bit_len;
            break;
        case ImuFilter::iir:
            bitstream = many_iir_bit;
            bitstream_length = many_iir_bit_len;
            break;
        case ImuFilter::none:
            return XST_FAILURE;
    }

    char description[16];
    snprintf(description, sizeof(description), "MANY %s", imu_filter_name(filter));
    loaded_imu_filter = ImuFilter::none;
    if (load_partial_bitstream(
            0U,
            bitstream,
            bitstream_length,
            description) != XST_SUCCESS) {
        return XST_FAILURE;
    }
    loaded_imu_filter = filter;
    return XST_SUCCESS;
}

}  // namespace dfx
