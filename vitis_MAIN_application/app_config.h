#pragma once

#include "xparameters.h"
#include "xil_types.h"

#include <stddef.h>

#if defined(XPAR_CNN_RAW_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_CNN_RAW_0_BASEADDR
#elif defined(XPAR_HLS_NETWORK_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_HLS_NETWORK_0_BASEADDR
#elif defined(XPAR_XHLS_NETWORK_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_XHLS_NETWORK_0_BASEADDR
#elif defined(XPAR_XCNN_VITIS_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_XCNN_VITIS_0_BASEADDR
#elif defined(XPAR_CNN_VITIS_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_CNN_VITIS_0_BASEADDR
#elif defined(XPAR_XSNN_IMU_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_XSNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_IMU_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_SNN_IMU_0_BASEADDR
#elif defined(XPAR_SNN_RAW_0_BASEADDR)
#define NETWORK_BASEADDR XPAR_SNN_RAW_0_BASEADDR
#else
#error "Reconfigurable network base address not found; regenerate the Vitis platform"
#endif

#if defined(XPAR_AXI_BRAM_CTRL_0_BASEADDR)
#define BRAM_BASEADDR XPAR_AXI_BRAM_CTRL_0_BASEADDR
#elif defined(XPAR_AXI_BRAM_CTRL_0_CTRL_BASEADDR)
#define BRAM_BASEADDR XPAR_AXI_BRAM_CTRL_0_CTRL_BASEADDR
#else
#define BRAM_BASEADDR 0x40020000U
#endif

#if defined(STDIN_BASEADDRESS)
#define UART_CONSOLE_BASEADDR STDIN_BASEADDRESS
#elif defined(XPAR_XUARTPS_0_BASEADDR)
#define UART_CONSOLE_BASEADDR XPAR_XUARTPS_0_BASEADDR
#elif defined(XPAR_PS7_UART_0_BASEADDR)
#define UART_CONSOLE_BASEADDR XPAR_PS7_UART_0_BASEADDR
#else
#error "PS UART base address not found; regenerate the Vitis platform"
#endif

#define NETWORK_TIMEOUT_POLLS 100000000U
#define UART_LINE_CAPACITY 160U
#define NETWORK_CONTROL_BASEADDR NETWORK_BASEADDR
#define NETWORK_CONTROL_R_BASEADDR (NETWORK_BASEADDR + 0x10000U)
#define IMU_SAMPLE_RATE_HZ 104U
#define IMU_DATA_FRACTIONAL_BITS 15
#define AP_CTRL_OFFSET 0x00U
#define CNN_AP_RETURN_OFFSET 0x10U
#define CNN_INPUT_OFFSET 0x10U
#define CNN_LOGITS_OFFSET 0x1cU
#define SNN_SPIKES_OFFSET 0x10U
#define SNN_PREDICTION_OFFSET 0x1cU
#define IMU_SAMPLE_BUFFER_OFFSET 0x20U
#define SNN_SPIKE_BUFFER_OFFSET 0x100U
#define SNN_SPIKE_BUFFER_CPU_ADDR \
    (BRAM_BASEADDR + SNN_SPIKE_BUFFER_OFFSET)
#define SNN_SPIKE_BUFFER_IP_ADDR SNN_SPIKE_BUFFER_CPU_ADDR
#define APP_CNN_INPUT_SAMPLES 208U
#define APP_CNN_INPUT_CHANNELS 6U
#define APP_CNN_CLASS_COUNT 5U
#define SNN_INPUT_SAMPLES 208U
#define SNN_INPUT_CHANNELS 6U
#define SNN_CLASS_COUNT 5U
#define DFX_GPIO_DATA_OFFSET 0x00U
#define DFX_GPIO_TRI_OFFSET 0x04U
#define DFX_NETWORK_DECOUPLE_MASK 0x1U
#define DFX_NETWORK_RESET_RELEASED_MASK 0x2U
#define IMU_READER_ENABLE_MASK 0x4U

enum class Network {
    cnn_raw,
    cnn_fir,
    cnn_iir,
    snn_raw,
    snn_fir,
    snn_iir,
    none
};

enum class ImuFilter {
    raw,
    fir,
    iir,
    none
};

static bool is_snn(Network network)
{
    return network == Network::snn_raw ||
           network == Network::snn_fir ||
           network == Network::snn_iir;
}

static const char *network_name(Network network)
{
    switch (network) {
        case Network::cnn_raw:
        case Network::snn_raw:
            return "RAW";
        case Network::cnn_fir:
        case Network::snn_fir:
            return "FIR";
        case Network::cnn_iir:
        case Network::snn_iir:
            return "IIR";
        case Network::none:
            return "NONE";
    }
    return "NONE";
}

static const char *network_type_name(Network network)
{
    return is_snn(network) ? "SNN" : "CNN";
}

static const char *imu_filter_name(ImuFilter filter)
{
    switch (filter) {
        case ImuFilter::raw:
            return "RAW";
        case ImuFilter::fir:
            return "FIR";
        case ImuFilter::iir:
            return "IIR";
        case ImuFilter::none:
            return "NONE";
    }
    return "NONE";
}

static u32 network_input_samples(Network network)
{
    return is_snn(network) ? SNN_INPUT_SAMPLES : APP_CNN_INPUT_SAMPLES;
}

static u32 network_input_channels(Network network)
{
    return is_snn(network) ? SNN_INPUT_CHANNELS : APP_CNN_INPUT_CHANNELS;
}

static_assert(
    APP_CNN_INPUT_SAMPLES == SNN_INPUT_SAMPLES &&
    APP_CNN_INPUT_CHANNELS == SNN_INPUT_CHANNELS &&
    APP_CNN_CLASS_COUNT == SNN_CLASS_COUNT,
    "both networks must use the same windows and classes"
);
static_assert(
    IMU_SAMPLE_BUFFER_OFFSET + 6U * sizeof(u32) <= SNN_SPIKE_BUFFER_OFFSET,
    "live IMU samples overlap the SNN spike buffer"
);
static_assert(
    SNN_SPIKE_BUFFER_OFFSET + (SNN_INPUT_SAMPLES / 2U) * sizeof(u32) <= 0x2000U,
    "SNN spike buffer exceeds the 8 KiB BRAM"
);
