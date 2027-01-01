/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef UTILS_H
#define UTILS_H

#include "core/datatypes.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Get the number of elements of an array.
 *
 * @param x: array.
 * @return number of elements.
 */
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))

/**
 * Perform division of two integer numbers, with rounding up of the result.
 *
 * @param n: dividend
 * @param d: divisor
 * @return ceil(n/d)
 */
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))

#define MIN(a, b) ((a) < (b) ? (a) : (b))

/**
 * This function allows to obtain the value of a given calibration parameter for
 * frequencies outside the calibration points. It works by searching the two
 * calibration points containing the target frequency and then by linearly
 * interpolating the calibration parameter among these two points.
 *
 * @param freq: target frequency for which a calibration value has to be
 * computed.
 * @param calPoints: pointer to the vector containing the frequencies of the
 * calibration points.
 * @param param: pointer to the vector containing the values for the calibration
 * parameter, it must have the same length of the one containing the frequencies
 * of calibration points.
 * @param elems: number of elements of both the vectors for calibration parameter
 * and frequencies.
 * @return value for the calibration parameter at the given frequency point.
 */
uint8_t interpCalParameter(const freq_t freq, const freq_t *calPoints,
                           const uint8_t *param, const uint8_t elems);

/**
 * Enumeration type for band identification.
 */
enum Band {
    BND_NONE = -1,
    BND_VHF = 0,
    BND_UHF = 1,
};

/**
 * Get the band a frequency belongs to, given the limits of the bands declared
 * by the hardware. A target that declares no band at all has no frequency in
 * a band: this is a deliberate fault, a reminder that support is needed for
 * radios whose working frequency is not VHF or UHF.
 *
 * @param freq: frequency, in Hz.
 * @return a value from enum Band identifying the band to which the frequency
 * belongs, BND_NONE if it is in none of them.
 */
enum Band getBandFromFrequency(const freq_t freq);

/**
 * Check whether a frequency lies in one of the bands declared by the hardware.
 *
 * @param freq: frequency, in Hz.
 * @return true if the frequency is within one of the bands of the radio.
 */
bool freqInBand(const freq_t freq);

/**
 * Convert a 4 byte BCD number to a 32-bit unsigned integer one.
 *
 * @param bcd: BCD number
 * @return unsigned integer representation of the BCD input.
 */
uint32_t bcdToBin(uint32_t bcd);

/**
 * Given a string containing a number expressed in decimal notation, remove all
 * the unnecessary trailing zeroes. I.e. the string "123.4560000" will be trimmed
 * down to "123.456". This function requires that the input string has at least
 * one decimal point and proceeds stripping the zeroes from the end to the beginning.
 *
 * @param str: string to be processed.
 */
void stripTrailingZeroes(char *str);

/**
 * Get the S-level corresponding to a given RSSI value in dBm.
 *
 * @param rssi: RSSI in dBm
 * @return S level, from S0 to S11
 */
uint8_t rssiToSlevel(const rssi_t rssi);

/**
 * Highest S-level: S9 + 20 dB, the last mark of the S-meter.
 */
#define SLEVEL_MAX 11

/**
 * Get the lowest RSSI value of an S-level, the inverse of rssiToSlevel().
 *
 * @param slevel: S level, from S0 to SLEVEL_MAX.
 * @return RSSI in dBm; for S0, the bottom of the scale (-127 dBm).
 */
rssi_t sLevelToRssi(const uint8_t slevel);

/**
 * Retrieve the CTCSS tone index given its frequency in tenths of Hz.
 *
 * @param freq: CTCSS frequency
 * @return tone index or 255 if the tone has not been found
 */
uint8_t ctcssFreqToIndex(const uint16_t freq);

/**
 * Convert coordinates from decimal value to Q1.23 representation.
 * The input value should be in decimal degrees multiplied by 1000000
 *
 * @param coord: coordinate in decimal degrees
 * @param unit: value, in degrees, corresponding to 1.0
 * @return coordinate in Q1.23 format
 */
static inline int32_t coordToFixedPoint(const int32_t coord, const uint8_t unit)
{
    int64_t tmp = (int64_t)coord;
    tmp *= ((1 << 23) - 1);
    tmp /= (unit * 1000000);

    return tmp;
}

/**
 * Convert coordinates from Q1.23 representation to decimal value.
 *
 * @param value: coordinate in Q1.23 format
 * @param unit: value, in degrees, corresponding to 1.0
 * @return coordinate in decimal degrees
 */
static inline int32_t fixedPointToCoord(const int32_t value, const uint8_t unit)
{
    int64_t tmp = (int64_t)value;
    tmp *= (unit * 1000000);
    tmp /= ((1 << 23) - 1);

    return tmp;
}

/**
 * Multiply two signed 16-bit values without wrap around.
 *
 * @param a: first value
 * @param b: second value
 * @return product of input parameters
 */
static inline int16_t s16_mulSat(int16_t a, int16_t b)
{
    int32_t result = (int32_t)a * (int32_t)b;

    if (result > INT16_MAX)
        return INT16_MAX;
    if (result < INT16_MIN)
        return INT16_MIN;

    return (int16_t)result;
}
#ifdef __cplusplus
}
#endif

#endif /* CALIB_UTILS_H */
