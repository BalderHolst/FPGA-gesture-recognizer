/******************************************************************************
* Copyright (C) 2023 Advanced Micro Devices, Inc. All Rights Reserved.
* SPDX-License-Identifier: MIT
******************************************************************************/
/*
 * helloworld.c: simple test application
 *
 * This application configures UART 16550 to baud rate 9600.
 * PS7 UART (Zynq) is not initialized by this application, since
 * bootrom/bsp configures it to baud rate 115200
 *
 * ------------------------------------------------
 * | UART TYPE   BAUD RATE                        |
 * ------------------------------------------------
 *   uartns550   9600
 *   uartlite    Configurable only in HW design
 *   ps7_uart    115200 (configured by bootrom/bsp)
 */

#include <stdio.h>
#include <xil_types.h>
#include "platform.h"
#include "xil_printf.h"
#include "xil_cache.h"
#include "xparameters.h"
#include "xbram.h"
#include "sleep.h"

#define BRAM_BASE XPAR_AXI_BRAM_CTRL_0_BASEADDR

#define MYMEM_u(A) ((volatile u32*)BRAM_BASE)[A]

XBram Bram;
XBram_Config *ConfigPtr;
int initBRAM();



    enum {
    ACC_X_ADDR = 0,
    ACC_Y_ADDR = 1,
    ACC_Z_ADDR = 2,
    GYRO_X_ADDR = 3,
    GYRO_Y_ADDR = 4,
    GYRO_Z_ADDR = 5
};



int main()
{
    init_platform();

    Xil_DCacheDisable();

	initBRAM();

	xil_printf("BRAM initialization complete.\r\n");


  // MYMEM_u(0) = 33;

  while (1)
{
    s32 ACC_X = (s32)MYMEM_u(ACC_X_ADDR) / 32768;
    s32 ACC_Y = (s32)MYMEM_u(ACC_Y_ADDR) / 32768;
    s32 ACC_Z = (s32)MYMEM_u(ACC_Z_ADDR) / 32768;

    s32 GYRO_X = (s32)MYMEM_u(GYRO_X_ADDR) / 32768;
    s32 GYRO_Y = (s32)MYMEM_u(GYRO_Y_ADDR) / 32768;
    s32 GYRO_Z = (s32)MYMEM_u(GYRO_Z_ADDR) / 32768;

    xil_printf("%d %d %d %d %d %d\r\n",
        ACC_X, ACC_Y, ACC_Z,
        GYRO_X, GYRO_Y, GYRO_Z
    );

    usleep(100000);
}

    cleanup_platform();
    return 0;
}


/*
 * This function initializes the BRAM driver. If an error occurs then exit
 */

int initBRAM()
{

	//BRAM initialization
	xil_printf("Initializing block RAM...\n\r");
	int Status;

	ConfigPtr = XBram_LookupConfig(XPAR_AXI_BRAM_CTRL_0_BASEADDR);
	if (ConfigPtr == (XBram_Config *) NULL) {
		return XST_FAILURE;
	}

	Status = XBram_CfgInitialize(&Bram, ConfigPtr,
			ConfigPtr->CtrlBaseAddress);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	xil_printf("Done.\r\n");
	return XST_SUCCESS;
}
