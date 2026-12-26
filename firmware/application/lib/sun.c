/*
 * File: sun.c
 * Description:
 *     Calculate sunrise and sunset from a date and a location. This uses
 *     integer math only, since we do not have an FPU. Angles are in hundredths
 *     of a degree and sines are scaled by 16384. The results are within a few
 *     minutes of the real values, given a location in whole degrees.
 */
#include "sun.h"

#define SUN_SINE_ONE 16384L
// sin(-0.833 degrees): The upper edge of the sun, with refraction
#define SUN_SINE_HORIZON -238L
// sin(23.44 degrees): The tilt of the earth
#define SUN_SINE_TILT 6517L

// sin(0) to sin(90) in steps of one degree
static const int16_t SUN_SINE_TABLE[] = {
    0, 286, 572, 857, 1143, 1428, 1713, 1997, 2280, 2563,
    2845, 3126, 3406, 3686, 3964, 4240, 4516, 4790, 5063, 5334,
    5604, 5872, 6138, 6402, 6664, 6924, 7182, 7438, 7692, 7943,
    8192, 8438, 8682, 8923, 9162, 9397, 9630, 9860, 10087, 10311,
    10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982, 12176, 12365,
    12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044,
    14189, 14330, 14466, 14598, 14726, 14849, 14968, 15082, 15191, 15296,
    15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
    16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382,
    16384
};

static const uint16_t SUN_DAYS_BEFORE_MONTH[] = {
    0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
};

/**
 * SunSine()
 *     Description:
 *         Get the sine of an angle
 *     Params:
 *         int32_t angle - The angle in hundredths of a degree
 *     Returns:
 *         int32_t - The sine, scaled by 16384
 */
static int32_t SunSine(int32_t angle)
{
    angle = angle % 36000;
    if (angle < 0) {
        angle += 36000;
    }
    uint8_t isNegative = 0;
    if (angle >= 18000) {
        angle -= 18000;
        isNegative = 1;
    }
    if (angle > 9000) {
        angle = 18000 - angle;
    }
    uint8_t idx = angle / 100;
    int32_t value = SUN_SINE_TABLE[idx];
    if (idx < 90) {
        value += ((SUN_SINE_TABLE[idx + 1] - value) * (angle % 100)) / 100;
    }
    return (isNegative == 1) ? -value : value;
}

/**
 * SunArcSine()
 *     Description:
 *         Get the angle for a given sine
 *     Params:
 *         int32_t value - The sine, scaled by 16384
 *     Returns:
 *         int32_t - The angle in hundredths of a degree (-9000 to 9000)
 */
static int32_t SunArcSine(int32_t value)
{
    int32_t target = (value < 0) ? -value : value;
    if (target >= SUN_SINE_ONE) {
        return (value < 0) ? -9000 : 9000;
    }
    uint8_t idx = 0;
    while (SUN_SINE_TABLE[idx + 1] <= target) {
        idx++;
    }
    int32_t base = SUN_SINE_TABLE[idx];
    int32_t angle = (int32_t) idx * 100;
    angle += ((target - base) * 100) / (SUN_SINE_TABLE[idx + 1] - base);
    return (value < 0) ? -angle : angle;
}

/**
 * SunGetWeekday()
 *     Description:
 *         Get the day of the week for a date
 *     Params:
 *         uint16_t year - The year
 *         uint8_t month - The month (1 - 12)
 *         uint8_t day - The day of the month
 *     Returns:
 *         uint8_t - The day of the week. 0 is Sunday
 */
static uint8_t SunGetWeekday(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint8_t monthOffsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) {
        year--;
    }
    return (
        year + year / 4 - year / 100 + year / 400 + monthOffsets[month - 1] + day
    ) % 7;
}

/**
 * SunGetDSTOffset()
 *     Description:
 *         Get the daylight saving time offset on a given date. The hour at
 *         which the clocks change is not considered.
 *     Params:
 *         uint8_t rule - SUN_DST_NONE, SUN_DST_EU or SUN_DST_US
 *         uint16_t year - The year
 *         uint8_t month - The month (1 - 12)
 *         uint8_t day - The day of the month
 *     Returns:
 *         int16_t - The offset in minutes
 */
int16_t SunGetDSTOffset(uint8_t rule, uint16_t year, uint8_t month, uint8_t day)
{
    uint8_t startDay = 0;
    uint8_t endDay = 0;
    uint8_t endMonth = 0;
    if (rule == SUN_DST_EU) {
        // Last Sunday of March until the last Sunday of October
        startDay = 31 - SunGetWeekday(year, 3, 31);
        endMonth = 10;
        endDay = 31 - SunGetWeekday(year, 10, 31);
    } else if (rule == SUN_DST_US) {
        // Second Sunday of March until the first Sunday of November
        startDay = 14 - SunGetWeekday(year, 3, 14);
        endMonth = 11;
        endDay = 7 - SunGetWeekday(year, 11, 7);
    } else {
        return 0;
    }
    if (
        (month > 3 || (month == 3 && day >= startDay)) &&
        (month < endMonth || (month == endMonth && day < endDay))
    ) {
        return 60;
    }
    return 0;
}

/**
 * SunGetTimes()
 *     Description:
 *         Calculate solar noon and the length of the day
 *     Params:
 *         uint16_t year - The year
 *         uint8_t month - The month (1 - 12)
 *         uint8_t day - The day of the month
 *         int16_t latitude - Whole degrees. North is positive
 *         int16_t longitude - Whole degrees. East is positive
 *         int16_t utcOffset - Minutes the clock is ahead of UTC, DST included
 *     Returns:
 *         SunTimes_t - The times, relative to the clock
 */
SunTimes_t SunGetTimes(
    uint16_t year,
    uint8_t month,
    uint8_t day,
    int16_t latitude,
    int16_t longitude,
    int16_t utcOffset
) {
    SunTimes_t times;
    // Keep away from the poles, where the cosine of the latitude is zero
    if (latitude > 89) {
        latitude = 89;
    } else if (latitude < -89) {
        latitude = -89;
    }
    // Days since January 1st at noon. Follow the leap year cycle in quarters
    // of a day so that every year uses the same position in the orbit
    int32_t days = SUN_DAYS_BEFORE_MONTH[month - 1] + day - 1;
    if (month > 2 && year % 4 == 0) {
        days++;
    }
    int32_t quarterDays = days * 4 - (year % 4);
    // Mean longitude and mean anomaly of the sun (0.98565 degrees per day)
    int32_t orbit = (quarterDays * 98565L) / 4000;
    int32_t meanLongitude = 28046 + orbit;
    int32_t anomaly = 35753 + orbit;
    int32_t eclipticLongitude = meanLongitude + (
        192 * SunSine(anomaly) + 2 * SunSine(2 * anomaly)
    ) / SUN_SINE_ONE;

    // Equation of time, in hundredths of a minute
    int32_t equation = (
        -766 * SunSine(anomaly) + 987 * SunSine(2 * eclipticLongitude)
    ) / SUN_SINE_ONE;
    int32_t noon = 720 - 4 * (int32_t) longitude + utcOffset - equation / 100;
    noon = noon % 1440;
    if (noon < 0) {
        noon += 1440;
    }
    times.noon = noon;

    int32_t declinationSine = (
        SUN_SINE_TILT * SunSine(eclipticLongitude)
    ) / SUN_SINE_ONE;
    int32_t declination = SunArcSine(declinationSine);
    int32_t latitudeAngle = (int32_t) latitude * 100;
    int32_t numerator = SUN_SINE_HORIZON - (
        SunSine(latitudeAngle) * declinationSine
    ) / SUN_SINE_ONE;
    int32_t denominator = (
        SunSine(9000 - latitudeAngle) * SunSine(9000 - declination)
    ) / SUN_SINE_ONE;
    // The sun moves one degree every four minutes
    int32_t hourAngle = 9000 - SunArcSine(
        (numerator * SUN_SINE_ONE) / denominator
    );
    times.halfDay = hourAngle / 25;
    return times;
}

/**
 * SunIsDown()
 *     Description:
 *         Check if a time is between sunset and sunrise
 *     Params:
 *         SunTimes_t *times - The times for the current date
 *         uint8_t hour - The current hour
 *         uint8_t minute - The current minute
 *     Returns:
 *         uint8_t - 1 between sunset and sunrise, 0 otherwise
 */
uint8_t SunIsDown(SunTimes_t *times, uint8_t hour, uint8_t minute)
{
    int16_t distance = (int16_t) hour * 60 + minute - times->noon;
    if (distance < 0) {
        distance = -distance;
    }
    // Solar noon may be closer when going through midnight
    if (distance > 720) {
        distance = 1440 - distance;
    }
    return (distance >= times->halfDay) ? 1 : 0;
}
