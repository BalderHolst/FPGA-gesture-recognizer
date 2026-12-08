// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2026.1 (64-bit)
// Tool Version Limit: 2026.06
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// Copyright 2022-2026 Advanced Micro Devices, Inc. All Rights Reserved.
// 
// ==============================================================
#ifndef __linux__

#include "xstatus.h"
#ifdef SDT
#include "xparameters.h"
#endif
#include "xsnn_imu.h"

extern XSnn_imu_Config XSnn_imu_ConfigTable[];

#ifdef SDT
XSnn_imu_Config *XSnn_imu_LookupConfig(UINTPTR BaseAddress) {
	XSnn_imu_Config *ConfigPtr = NULL;

	int Index;

	for (Index = (u32)0x0; XSnn_imu_ConfigTable[Index].Name != NULL; Index++) {
		if (!BaseAddress || XSnn_imu_ConfigTable[Index].Control_BaseAddress == BaseAddress) {
			ConfigPtr = &XSnn_imu_ConfigTable[Index];
			break;
		}
	}

	return ConfigPtr;
}

int XSnn_imu_Initialize(XSnn_imu *InstancePtr, UINTPTR BaseAddress) {
	XSnn_imu_Config *ConfigPtr;

	Xil_AssertNonvoid(InstancePtr != NULL);

	ConfigPtr = XSnn_imu_LookupConfig(BaseAddress);
	if (ConfigPtr == NULL) {
		InstancePtr->IsReady = 0;
		return (XST_DEVICE_NOT_FOUND);
	}

	return XSnn_imu_CfgInitialize(InstancePtr, ConfigPtr);
}
#else
XSnn_imu_Config *XSnn_imu_LookupConfig(u16 DeviceId) {
	XSnn_imu_Config *ConfigPtr = NULL;

	int Index;

	for (Index = 0; Index < XPAR_XSNN_IMU_NUM_INSTANCES; Index++) {
		if (XSnn_imu_ConfigTable[Index].DeviceId == DeviceId) {
			ConfigPtr = &XSnn_imu_ConfigTable[Index];
			break;
		}
	}

	return ConfigPtr;
}

int XSnn_imu_Initialize(XSnn_imu *InstancePtr, u16 DeviceId) {
	XSnn_imu_Config *ConfigPtr;

	Xil_AssertNonvoid(InstancePtr != NULL);

	ConfigPtr = XSnn_imu_LookupConfig(DeviceId);
	if (ConfigPtr == NULL) {
		InstancePtr->IsReady = 0;
		return (XST_DEVICE_NOT_FOUND);
	}

	return XSnn_imu_CfgInitialize(InstancePtr, ConfigPtr);
}
#endif

#endif

