#include "xparameters.h"
#include "xil_cache.h"
#include "xil_printf.h"
#include "xstatus.h"
#include "xil_types.h"
#include "xcnn_vitis.h"
#include "gesture_cnn_1d_network.h"

#include <stdint.h>

#if defined(XPAR_XCNN_VITIS_0_BASEADDR)
#define CNN_BASEADDR XPAR_XCNN_VITIS_0_BASEADDR
#elif defined(XPAR_CNN_VITIS_0_BASEADDR)
#define CNN_BASEADDR XPAR_CNN_VITIS_0_BASEADDR
#else
#error "CNN base address not found; check xparameters.h for the cnn_vitis IP"
#endif

#define CNN_TIMEOUT_POLLS 100000000U
#define CNN_LOGIT_CANARY INT16_MIN

static int16_t cnn_input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS]
    __attribute__((aligned(64)));
static int16_t cnn_logits[CNN_CLASS_COUNT] __attribute__((aligned(64)));

int main(void) {
    Xil_DCacheDisable();

    XCnn_vitis cnn;
    u32 timeout;
    u64 expected_input_address;
    u64 expected_logits_address;
    u64 programmed_input_address;
    u64 programmed_logits_address;
    int predicted_from_logits = 0;
    int returned_prediction;

    xil_printf("\r\n===== CNN Vitis accelerator smoke test =====\r\n");
    xil_printf("Input: all-zero normalized samples\r\n");

    for (int i = 0; i < CNN_CLASS_COUNT; ++i) {
        cnn_logits[i] = CNN_LOGIT_CANARY;
    }

    if (XCnn_vitis_Initialize(&cnn, CNN_BASEADDR) != XST_SUCCESS) {
        xil_printf("ERROR: CNN driver initialization failed\r\n");
        return XST_FAILURE;
    }

    // UINTPTR t = cnn.Control_BaseAddress;
    // cnn.Control_BaseAddress = cnn.Control_r_BaseAddress;
    // cnn.Control_r_BaseAddress = t;

    u32 ap = XCnn_vitis_ReadReg(cnn.Control_BaseAddress, XCNN_VITIS_CONTROL_ADDR_AP_CTRL);
    if (!(ap & 0x4)) {
        xil_printf("ERROR: no ap_idle at Control base 0x%08x (read 0x%08x)\r\n",
                (u32)cnn.Control_BaseAddress, ap);
        return XST_FAILURE;
    }



    //Xil_DCacheFlushRange((INTPTR)cnn_input, sizeof(cnn_input));
    //Xil_DCacheFlushRange((INTPTR)cnn_logits, sizeof(cnn_logits));

    xil_printf("Control   base = 0x%08x\r\n", (u32)cnn.Control_BaseAddress);
    xil_printf("Control_r base = 0x%08x\r\n", (u32)cnn.Control_r_BaseAddress);
    for (u32 off = 0; off < 0x30; off += 4) {
        xil_printf("C  +0x%02x = 0x%08x   Cr +0x%02x = 0x%08x\r\n",
            off, Xil_In32(cnn.Control_BaseAddress + off),
            off, Xil_In32(cnn.Control_r_BaseAddress + off));
    }   

    expected_input_address = (u64)(UINTPTR)cnn_input;
    expected_logits_address = (u64)(UINTPTR)cnn_logits;
    XCnn_vitis_Set_input_r(&cnn, expected_input_address);
    XCnn_vitis_Set_logits(&cnn, expected_logits_address);
    programmed_input_address = XCnn_vitis_Get_input_r(&cnn);
    programmed_logits_address = XCnn_vitis_Get_logits(&cnn);

    xil_printf("input address : expected=0x%08x%08x read=0x%08x%08x\r\n",
               (u32)(expected_input_address >> 32),
               (u32)expected_input_address,
               (u32)(programmed_input_address >> 32),
               (u32)programmed_input_address);
    xil_printf("logits address: expected=0x%08x%08x read=0x%08x%08x\r\n",
               (u32)(expected_logits_address >> 32),
               (u32)expected_logits_address,
               (u32)(programmed_logits_address >> 32),
               (u32)programmed_logits_address);
    if (programmed_input_address != expected_input_address ||
        programmed_logits_address != expected_logits_address) {
        xil_printf("ERROR: CNN pointer registers did not retain the buffer addresses\r\n");
        return XST_FAILURE;
    }

    XCnn_vitis_Start(&cnn);

    for (timeout = 0; timeout < CNN_TIMEOUT_POLLS; ++timeout) {
        if (XCnn_vitis_IsDone(&cnn)) {
            break;
        }
    }
    if (timeout == CNN_TIMEOUT_POLLS) {
        const u32 control = XCnn_vitis_ReadReg(
            cnn.Control_BaseAddress, XCNN_VITIS_CONTROL_ADDR_AP_CTRL);
        const u64 input_address = XCnn_vitis_Get_input_r(&cnn);
        const u64 logits_address = XCnn_vitis_Get_logits(&cnn);
        xil_printf("ERROR: CNN timed out waiting for completion\r\n");
        xil_printf("AP_CTRL @ 0x%08x = 0x%08x\r\n",
                   (u32)cnn.Control_BaseAddress, control);
        xil_printf("input = 0x%08x%08x, logits = 0x%08x%08x\r\n",
                   (u32)(input_address >> 32), (u32)input_address,
                   (u32)(logits_address >> 32), (u32)logits_address);
        return XST_FAILURE;
    }

    Xil_DCacheInvalidateRange((INTPTR)cnn_logits, sizeof(cnn_logits));
    returned_prediction = (int)XCnn_vitis_Get_return(&cnn);

    for (int class_index = 0; class_index < CNN_CLASS_COUNT; ++class_index) {
        if (cnn_logits[class_index] == CNN_LOGIT_CANARY) {
            xil_printf("ERROR: logit %d was not written\r\n", class_index);
            return XST_FAILURE;
        }
        xil_printf("logit[%d] raw Q8.8 = %d\r\n",
                   class_index, (int)cnn_logits[class_index]);
        if (cnn_logits[class_index] > cnn_logits[predicted_from_logits]) {
            predicted_from_logits = class_index;
        }
    }

    xil_printf("Returned prediction: %d\r\n", returned_prediction);
    xil_printf("Argmax of logits  : %d\r\n", predicted_from_logits);

    if (returned_prediction < 0 ||
        returned_prediction >= CNN_CLASS_COUNT ||
        returned_prediction != predicted_from_logits) {
        xil_printf("FAIL: prediction does not match the output logits\r\n");
        return XST_FAILURE;
    }

    xil_printf("PASS: accelerator completed and returned consistent outputs\r\n");
    return XST_SUCCESS;
}
