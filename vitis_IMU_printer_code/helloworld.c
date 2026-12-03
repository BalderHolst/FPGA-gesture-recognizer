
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

/*
 * BRAM_LED.c: simple BRAM_LED test application
 *
 * By: Emad Samuel Malki Ebeid
 * email: esme@mmmmi.sdu.dk
 *
 * ------------------------------------------------
 * | UART TYPE   BAUD RATE                        |
 * ------------------------------------------------
 *   ps7_uart    115200 (configured by bootrom/bsp)
 */

#include <stdio.h>
#include <xil_types.h>
#include "platform.h"
#include "xil_printf.h"
#include "xil_cache.h"
#include "xparameters.h"
#include "xbram.h"
#include "xiltimer.h"

#define BRAM_BASE XPAR_AXI_BRAM_CTRL_0_BASEADDR
#define SAMPLE_RATE_HZ 104U

#define MYMEM_u(A) ((volatile u32*)BRAM_BASE)[A]

XBram Bram;
XBram_Config *ConfigPtr;
int initBRAM();

static void wait_for_next_sample(XTime *next_sample, u32 *fractional_remainder)
{
    const XTime whole_period = COUNTS_PER_SECOND / SAMPLE_RATE_HZ;
    const u32 fractional_period =
        (u32)(COUNTS_PER_SECOND % SAMPLE_RATE_HZ);
    XTime now;

    do {
        *next_sample += whole_period;
        *fractional_remainder += fractional_period;
        if (*fractional_remainder >= SAMPLE_RATE_HZ) {
            ++*next_sample;
            *fractional_remainder -= SAMPLE_RATE_HZ;
        }

        XTime_GetTime(&now);
    } while (now >= *next_sample);

    do {
        XTime_GetTime(&now);
    } while (now < *next_sample);
}

enum {
    WHO_AM_I = 0,
    ACC_X_low = 1,
    ACC_X_high = 2,
    ACC_Y_low = 3,
    ACC_Y_high = 4,
    ACC_Z_low = 5,
    ACC_Z_high= 6,

    GYRO_X_low = 7,
    GYRO_X_high = 8,
    GYRO_Y_low = 9,
    GYRO_Y_high = 10,
    GYRO_Z_low = 11,
    GYRO_Z_high= 12,
};


int main()
{
    init_platform();

    Xil_DCacheDisable();

	initBRAM();

	xil_printf("BRAM initialization complete.\r\n");

    if (XilSleepTimer_Init(&TimerInst) != XST_SUCCESS) {
        xil_printf("Timer initialization failed.\r\n");
        cleanup_platform();
        return XST_FAILURE;
    }
    TimerInst.XTimer_ModifyInterval(&TimerInst, 1, XTIMER_DELAY_USEC);

    XTime next_sample;
    u32 fractional_remainder = 0;
    XTime_GetTime(&next_sample);

  while (1)
  {

    s16 ACC_X = (MYMEM_u(ACC_X_high) << 8) | MYMEM_u(ACC_X_low);
    s16 ACC_Y = (MYMEM_u(ACC_Y_high) << 8) | MYMEM_u(ACC_Y_low);
    s16 ACC_Z = (MYMEM_u(ACC_Z_high) << 8) | MYMEM_u(ACC_Z_low);

    s16 GYRO_X = (MYMEM_u(GYRO_X_high) << 8) | MYMEM_u(GYRO_X_low);
    s16 GYRO_Y = (MYMEM_u(GYRO_Y_high) << 8) | MYMEM_u(GYRO_Y_low);
    s16 GYRO_Z = (MYMEM_u(GYRO_Z_high) << 8) | MYMEM_u(GYRO_Z_low);

    
    xil_printf("%d %d %d %d %d %d\r\n",
        ACC_X, ACC_Y, ACC_Z,
        GYRO_X, GYRO_Y, GYRO_Z
    );

    wait_for_next_sample(&next_sample, &fractional_remainder);

  } //end while loop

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
