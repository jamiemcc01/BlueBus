/*
 * File: sun.h
 * Description:
 *     Calculate sunrise and sunset from a date and a location
 */
#ifndef SUN_H
#define SUN_H
#include <stdint.h>

#define SUN_DST_NONE 0x00
#define SUN_DST_EU 0x01
#define SUN_DST_US 0x02

/**
 * SunTimes_t
 *     noon: Solar noon in minutes after midnight, clock time (0 - 1439)
 *     halfDay: Minutes between solar noon and sunset. 0 when the sun does not
 *         rise and 720 when it does not set
 */
typedef struct SunTimes_t {
    int16_t noon;
    int16_t halfDay;
} SunTimes_t;

int16_t SunGetDSTOffset(uint8_t, uint16_t, uint8_t, uint8_t);
SunTimes_t SunGetTimes(uint16_t, uint8_t, uint8_t, int16_t, int16_t, int16_t);
uint8_t SunIsDown(SunTimes_t *, uint8_t, uint8_t);
#endif /* SUN_H */
