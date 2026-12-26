#pragma once

#include "app_config.h"

#include "xuartps_hw.h"
#include "xil_printf.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace uart {

static bool command_equals(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        if (tolower(static_cast<unsigned char>(*left)) !=
            tolower(static_cast<unsigned char>(*right))) {
            return false;
        }
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

static int read_line(char *buffer, size_t capacity)
{
    size_t length = 0;
    int overflow = 0;

    for (;;) {
        const char character = (char)inbyte();
        if (character == '\r' || character == '\n') {
            break;
        }
        if (length + 1U < capacity && !overflow) {
            buffer[length++] = character;
        } else {
            overflow = 1;
        }
    }

    if (overflow) {
        return -1;
    }
    buffer[length] = '\0';
    return 1;
}

static bool has_pending_input(void)
{
    return XUartPs_IsReceiveData(UART_CONSOLE_BASEADDR) != 0U;
}

// Waits until the last character has left the UART.
static void wait_until_sent(void)
{
    while ((XUartPs_ReadReg(UART_CONSOLE_BASEADDR, XUARTPS_SR_OFFSET) &
            (XUARTPS_SR_TXEMPTY | XUARTPS_SR_TACTIVE)) != XUARTPS_SR_TXEMPTY) {
    }
}

// Parses "<command>" or "<command> <count>". Returns false if the line is neither.
static bool parse_count_command(
    const char *line,
    const char *command,
    u32 default_count,
    u32 maximum,
    u32 *count)
{
    while (*command != '\0') {
        if (tolower(static_cast<unsigned char>(*line)) !=
            tolower(static_cast<unsigned char>(*command))) {
            return false;
        }
        ++line;
        ++command;
    }
    *count = default_count;
    if (*line == '\0') {
        return true;
    }
    if (*line != ' ' || !isdigit(static_cast<unsigned char>(line[1]))) {
        return false;
    }
    char *end = NULL;
    errno = 0;
    const unsigned long value = strtoul(line + 1, &end, 10);
    if (errno == ERANGE || *end != '\0' || value < 1U || value > maximum) {
        return false;
    }
    *count = (u32)value;
    return true;
}

static Network parse_network_command(const char *line)
{
    if (command_equals(line, "CNN RAW")) {
        return Network::cnn_raw;
    }
    if (command_equals(line, "CNN FIR")) {
        return Network::cnn_fir;
    }
    if (command_equals(line, "CNN IIR")) {
        return Network::cnn_iir;
    }
    if (command_equals(line, "SNN RAW")) {
        return Network::snn_raw;
    }
    if (command_equals(line, "SNN FIR")) {
        return Network::snn_fir;
    }
    if (command_equals(line, "SNN IIR")) {
        return Network::snn_iir;
    }
    return Network::none;
}

static ImuFilter parse_imu_command(const char *line)
{
    if (command_equals(line, "IMU RAW")) {
        return ImuFilter::raw;
    }
    if (command_equals(line, "IMU FIR")) {
        return ImuFilter::fir;
    }
    if (command_equals(line, "IMU IIR")) {
        return ImuFilter::iir;
    }
    return ImuFilter::none;
}

static int parse_upload_header(const char *line, u32 expected_samples)
{
    static const char command[] = "infer-upload";
    const char *cursor = line + sizeof(command) - 1U;
    char *end = NULL;
    unsigned long sample_count;

    if (strncmp(line, command, sizeof(command) - 1U) != 0 ||
        !isspace((unsigned char)*cursor)) {
        return 0;
    }
    while (isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    if (!isdigit((unsigned char)*cursor)) {
        return 0;
    }

    errno = 0;
    sample_count = strtoul(cursor, &end, 10);
    if (errno == ERANGE || end == cursor) {
        return 0;
    }
    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return 0;
    }
    return sample_count == expected_samples ? 1 : -1;
}

static float read_float32_le(void)
{
    const u32 byte0 = (u32)(u8)inbyte();
    const u32 byte1 = (u32)(u8)inbyte();
    const u32 byte2 = (u32)(u8)inbyte();
    const u32 byte3 = (u32)(u8)inbyte();
    const u32 bits =
        byte0 |
        (byte1 << 8) |
        (byte2 << 16) |
        (byte3 << 24);
    float value;

    memcpy(&value, &bits, sizeof(value));
    return value;
}

}  // namespace uart
