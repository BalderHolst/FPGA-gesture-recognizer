#pragma once

#include "xil_io.h"
#include "xil_types.h"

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

}  // namespace accelerator
