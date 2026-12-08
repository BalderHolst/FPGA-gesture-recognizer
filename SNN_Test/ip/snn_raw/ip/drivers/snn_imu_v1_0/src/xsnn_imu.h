// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2026.1 (64-bit)
// Tool Version Limit: 2026.06
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// Copyright 2022-2026 Advanced Micro Devices, Inc. All Rights Reserved.
// 
// ==============================================================
#ifndef XSNN_IMU_H
#define XSNN_IMU_H

#ifdef __cplusplus
extern "C" {
#endif

/***************************** Include Files *********************************/
#ifndef __linux__
#include "xil_types.h"
#include "xil_assert.h"
#include "xstatus.h"
#include "xil_io.h"
#else
#include <stdint.h>
#include <assert.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stddef.h>
#endif
#include "xsnn_imu_hw.h"

/**************************** Type Definitions ******************************/
#ifdef __linux__
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#else
typedef struct {
#ifdef SDT
    char *Name;
#else
    u16 DeviceId;
#endif
    u64 Control_BaseAddress;
} XSnn_imu_Config;
#endif

typedef struct {
    u64 Control_BaseAddress;
    u32 IsReady;
} XSnn_imu;

typedef u32 word_type;

/***************** Macros (Inline Functions) Definitions *********************/
#ifndef __linux__
#define XSnn_imu_WriteReg(BaseAddress, RegOffset, Data) \
    Xil_Out32((BaseAddress) + (RegOffset), (u32)(Data))
#define XSnn_imu_ReadReg(BaseAddress, RegOffset) \
    Xil_In32((BaseAddress) + (RegOffset))
#else
#define XSnn_imu_WriteReg(BaseAddress, RegOffset, Data) \
    *(volatile u32*)((BaseAddress) + (RegOffset)) = (u32)(Data)
#define XSnn_imu_ReadReg(BaseAddress, RegOffset) \
    *(volatile u32*)((BaseAddress) + (RegOffset))

#define Xil_AssertVoid(expr)    assert(expr)
#define Xil_AssertNonvoid(expr) assert(expr)

#define XST_SUCCESS             0
#define XST_DEVICE_NOT_FOUND    2
#define XST_OPEN_DEVICE_FAILED  3
#define XIL_COMPONENT_IS_READY  1
#endif

/************************** Function Prototypes *****************************/
#ifndef __linux__
#ifdef SDT
int XSnn_imu_Initialize(XSnn_imu *InstancePtr, UINTPTR BaseAddress);
XSnn_imu_Config* XSnn_imu_LookupConfig(UINTPTR BaseAddress);
#else
int XSnn_imu_Initialize(XSnn_imu *InstancePtr, u16 DeviceId);
XSnn_imu_Config* XSnn_imu_LookupConfig(u16 DeviceId);
#endif
int XSnn_imu_CfgInitialize(XSnn_imu *InstancePtr, XSnn_imu_Config *ConfigPtr);
#else
int XSnn_imu_Initialize(XSnn_imu *InstancePtr, const char* InstanceName);
int XSnn_imu_Release(XSnn_imu *InstancePtr);
#endif

void XSnn_imu_Start(XSnn_imu *InstancePtr);
u32 XSnn_imu_IsDone(XSnn_imu *InstancePtr);
u32 XSnn_imu_IsIdle(XSnn_imu *InstancePtr);
u32 XSnn_imu_IsReady(XSnn_imu *InstancePtr);
void XSnn_imu_EnableAutoRestart(XSnn_imu *InstancePtr);
void XSnn_imu_DisableAutoRestart(XSnn_imu *InstancePtr);

void XSnn_imu_Set_spikes(XSnn_imu *InstancePtr, u64 Data);
u64 XSnn_imu_Get_spikes(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_pred_r(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_pred_r_vld(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_scores_BaseAddress(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_scores_HighAddress(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_scores_TotalBytes(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_scores_BitWidth(XSnn_imu *InstancePtr);
u32 XSnn_imu_Get_scores_Depth(XSnn_imu *InstancePtr);
u32 XSnn_imu_Write_scores_Words(XSnn_imu *InstancePtr, int offset, word_type *data, int length);
u32 XSnn_imu_Read_scores_Words(XSnn_imu *InstancePtr, int offset, word_type *data, int length);
u32 XSnn_imu_Write_scores_Bytes(XSnn_imu *InstancePtr, int offset, char *data, int length);
u32 XSnn_imu_Read_scores_Bytes(XSnn_imu *InstancePtr, int offset, char *data, int length);

void XSnn_imu_InterruptGlobalEnable(XSnn_imu *InstancePtr);
void XSnn_imu_InterruptGlobalDisable(XSnn_imu *InstancePtr);
void XSnn_imu_InterruptEnable(XSnn_imu *InstancePtr, u32 Mask);
void XSnn_imu_InterruptDisable(XSnn_imu *InstancePtr, u32 Mask);
void XSnn_imu_InterruptClear(XSnn_imu *InstancePtr, u32 Mask);
u32 XSnn_imu_InterruptGetEnabled(XSnn_imu *InstancePtr);
u32 XSnn_imu_InterruptGetStatus(XSnn_imu *InstancePtr);

#ifdef __cplusplus
}
#endif

#endif
