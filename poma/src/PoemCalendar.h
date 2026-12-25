// PoemCalendar — which day of the poem calendar a moment falls on.
//
// HARDWARE.md §6: today's poem is a pure function of the date, never a
// counter, so a missed wake or a week without power cannot put it out of step:
//     index = (days since the start date) % poem count
//
// A "day" runs from CHANGE_HOUR to CHANGE_HOUR, so the poem changes at 4 am
// while nobody is reading, not at midnight.

#pragma once

#include <RTClib.h>

namespace calendar {

// The day that shows poem 1: Christmas Day 2026.
constexpr uint16_t START_YEAR = 2026;
constexpr uint8_t START_MONTH = 12;
constexpr uint8_t START_DAY = 25;

constexpr uint8_t CHANGE_HOUR = 4;  // HARDWARE.md §6: POEM_CHANGE_HOUR

// 0 on the start day, 1 the day after, and so on. Before the start day it is
// also 0, so a device switched on early shows poem 1 until poem 1's day comes.
int dayNumber(const DateTime &now);

// The calendar date of a day number: 0 is the start date.
DateTime dateOfDay(int dayNumber);

}  // namespace calendar
