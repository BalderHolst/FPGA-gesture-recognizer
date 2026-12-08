// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2026.1 (64-bit)
// Tool Version Limit: 2026.06
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// Copyright 2022-2026 Advanced Micro Devices, Inc. All Rights Reserved.
// 
// ==============================================================
/***************************** Include Files *********************************/
#include "xsnn_imu.h"

/************************** Function Implementation *************************/
#ifndef __linux__
int XSnn_imu_CfgInitialize(XSnn_imu *InstancePtr, XSnn_imu_Config *ConfigPtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(ConfigPtr != NULL);

    InstancePtr->Control_BaseAddress = ConfigPtr->Control_BaseAddress;
    InstancePtr->IsReady = XIL_COMPONENT_IS_READY;

    return XST_SUCCESS;
}
#endif

void XSnn_imu_Start(XSnn_imu *InstancePtr) {
    u32 Data;

    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL) & 0x80;
    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL, Data | 0x01);
}

u32 XSnn_imu_IsDone(XSnn_imu *InstancePtr) {
    u32 Data;

    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL);
    return (Data >> 1) & 0x1;
}

u32 XSnn_imu_IsIdle(XSnn_imu *InstancePtr) {
    u32 Data;

    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL);
    return (Data >> 2) & 0x1;
}

u32 XSnn_imu_IsReady(XSnn_imu *InstancePtr) {
    u32 Data;

    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL);
    // check ap_start to see if the pcore is ready for next input
    return !(Data & 0x1);
}

void XSnn_imu_EnableAutoRestart(XSnn_imu *InstancePtr) {
    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL, 0x80);
}

void XSnn_imu_DisableAutoRestart(XSnn_imu *InstancePtr) {
    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_AP_CTRL, 0);
}

void XSnn_imu_Set_spikes(XSnn_imu *InstancePtr, u64 Data) {
    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_SPIKES_DATA, (u32)(Data));
    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_SPIKES_DATA + 4, (u32)(Data >> 32));
}

u64 XSnn_imu_Get_spikes(XSnn_imu *InstancePtr) {
    u64 Data;

    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_SPIKES_DATA);
    Data += (u64)XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_SPIKES_DATA + 4) << 32;
    return Data;
}

u32 XSnn_imu_Get_pred_r(XSnn_imu *InstancePtr) {
    u32 Data;

    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_PRED_R_DATA);
    return Data;
}

u32 XSnn_imu_Get_pred_r_vld(XSnn_imu *InstancePtr) {
    u32 Data;

    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Data = XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_PRED_R_CTRL);
    return Data & 0x1;
}

u32 XSnn_imu_Get_scores_BaseAddress(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return (InstancePtr->Control_BaseAddress + XSNN_IMU_CONTROL_ADDR_SCORES_BASE);
}

u32 XSnn_imu_Get_scores_HighAddress(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return (InstancePtr->Control_BaseAddress + XSNN_IMU_CONTROL_ADDR_SCORES_HIGH);
}

u32 XSnn_imu_Get_scores_TotalBytes(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return (XSNN_IMU_CONTROL_ADDR_SCORES_HIGH - XSNN_IMU_CONTROL_ADDR_SCORES_BASE + 1);
}

u32 XSnn_imu_Get_scores_BitWidth(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return XSNN_IMU_CONTROL_WIDTH_SCORES;
}

u32 XSnn_imu_Get_scores_Depth(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return XSNN_IMU_CONTROL_DEPTH_SCORES;
}

u32 XSnn_imu_Write_scores_Words(XSnn_imu *InstancePtr, int offset, word_type *data, int length) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr -> IsReady == XIL_COMPONENT_IS_READY);

    int i;

    if ((offset + length)*4 > (XSNN_IMU_CONTROL_ADDR_SCORES_HIGH - XSNN_IMU_CONTROL_ADDR_SCORES_BASE + 1))
        return 0;

    for (i = 0; i < length; i++) {
        *(int *)(InstancePtr->Control_BaseAddress + XSNN_IMU_CONTROL_ADDR_SCORES_BASE + (offset + i)*4) = *(data + i);
    }
    return length;
}

u32 XSnn_imu_Read_scores_Words(XSnn_imu *InstancePtr, int offset, word_type *data, int length) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr -> IsReady == XIL_COMPONENT_IS_READY);

    int i;

    if ((offset + length)*4 > (XSNN_IMU_CONTROL_ADDR_SCORES_HIGH - XSNN_IMU_CONTROL_ADDR_SCORES_BASE + 1))
        return 0;

    for (i = 0; i < length; i++) {
        *(data + i) = *(int *)(InstancePtr->Control_BaseAddress + XSNN_IMU_CONTROL_ADDR_SCORES_BASE + (offset + i)*4);
    }
    return length;
}

u32 XSnn_imu_Write_scores_Bytes(XSnn_imu *InstancePtr, int offset, char *data, int length) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr -> IsReady == XIL_COMPONENT_IS_READY);

    int i;

    if ((offset + length) > (XSNN_IMU_CONTROL_ADDR_SCORES_HIGH - XSNN_IMU_CONTROL_ADDR_SCORES_BASE + 1))
        return 0;

    for (i = 0; i < length; i++) {
        *(char *)(InstancePtr->Control_BaseAddress + XSNN_IMU_CONTROL_ADDR_SCORES_BASE + offset + i) = *(data + i);
    }
    return length;
}

u32 XSnn_imu_Read_scores_Bytes(XSnn_imu *InstancePtr, int offset, char *data, int length) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr -> IsReady == XIL_COMPONENT_IS_READY);

    int i;

    if ((offset + length) > (XSNN_IMU_CONTROL_ADDR_SCORES_HIGH - XSNN_IMU_CONTROL_ADDR_SCORES_BASE + 1))
        return 0;

    for (i = 0; i < length; i++) {
        *(data + i) = *(char *)(InstancePtr->Control_BaseAddress + XSNN_IMU_CONTROL_ADDR_SCORES_BASE + offset + i);
    }
    return length;
}

void XSnn_imu_InterruptGlobalEnable(XSnn_imu *InstancePtr) {
    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_GIE, 1);
}

void XSnn_imu_InterruptGlobalDisable(XSnn_imu *InstancePtr) {
    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_GIE, 0);
}

void XSnn_imu_InterruptEnable(XSnn_imu *InstancePtr, u32 Mask) {
    u32 Register;

    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Register =  XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_IER);
    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_IER, Register | Mask);
}

void XSnn_imu_InterruptDisable(XSnn_imu *InstancePtr, u32 Mask) {
    u32 Register;

    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    Register =  XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_IER);
    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_IER, Register & (~Mask));
}

void XSnn_imu_InterruptClear(XSnn_imu *InstancePtr, u32 Mask) {
    Xil_AssertVoid(InstancePtr != NULL);
    Xil_AssertVoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    XSnn_imu_WriteReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_ISR, Mask);
}

u32 XSnn_imu_InterruptGetEnabled(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_IER);
}

u32 XSnn_imu_InterruptGetStatus(XSnn_imu *InstancePtr) {
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(InstancePtr->IsReady == XIL_COMPONENT_IS_READY);

    return XSnn_imu_ReadReg(InstancePtr->Control_BaseAddress, XSNN_IMU_CONTROL_ADDR_ISR);
}

