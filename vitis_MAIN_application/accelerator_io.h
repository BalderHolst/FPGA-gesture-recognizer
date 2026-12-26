#pragma once

#include "app_config.h"

#include "xil_io.h"
#include "xil_types.h"
#include "xpseudo_asm.h"
#include "xstatus.h"

namespace accelerator {

static void write_u64(UINTPTR address, u64 value)
{
    Xil_Out32(address, (u32)value);
    Xil_Out32(address + 4U, (u32)(value >> 32));
}

static u64 read_u64(UINTPTR address)
{
    return (u64)Xil_In32(address) |
           ((u64)Xil_In32(address + 4U) << 32);
}

// Starts the loaded network and waits until it is done.
static int run(void)
{
    // The input buffer must be in memory before the accelerator starts.
    dsb();
    const u32 control = Xil_In32(NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET);
    Xil_Out32(
        NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET,
        (control & 0x80U) | 0x01U
    );
    for (u32 timeout = 0; timeout < NETWORK_TIMEOUT_POLLS; ++timeout) {
        if (Xil_In32(NETWORK_CONTROL_BASEADDR + AP_CTRL_OFFSET) & 0x02U) {
            return XST_SUCCESS;
        }
    }
    return XST_FAILURE;
}

}  // namespace accelerator
