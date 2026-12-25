#include "PoemCalendar.h"

namespace calendar {

int dayNumber(const DateTime &now) {
  // Shift back by the change hour, so 03:59 still counts as the day before.
  DateTime shifted = now - TimeSpan(0, CHANGE_HOUR, 0, 0);
  DateTime day(shifted.year(), shifted.month(), shifted.day());
  DateTime start(START_YEAR, START_MONTH, START_DAY);
  if (day < start) return 0;

  // Both are midnight on a calendar date, in the same local time with no
  // daylight saving, so the difference is a whole number of days.
  return (day.unixtime() - start.unixtime()) / 86400UL;
}

DateTime dateOfDay(int dayNumber) {
  return DateTime(START_YEAR, START_MONTH, START_DAY) + TimeSpan(dayNumber, 0, 0, 0);
}

}  // namespace calendar
