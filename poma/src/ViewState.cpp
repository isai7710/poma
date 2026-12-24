#include "ViewState.h"

namespace {
const char *const NVS_KEY_VIEW = "view";
const char *const NVS_KEY_DAY = "day";  // the calendar day the view was saved on
}  // namespace

ViewState::ViewState(Preferences &prefs)
  : prefs_(prefs) {}

void ViewState::setToday(int day, int dailyIndex) {
  dailyIndex_ = dailyIndex;
  newDay_ = prefs_.getInt(NVS_KEY_DAY, -1) != day;
  if (newDay_) {
    prefs_.putInt(NVS_KEY_DAY, day);
    moveTo(dailyIndex_);
  } else {
    viewIndex_ = constrain(prefs_.getInt(NVS_KEY_VIEW, dailyIndex_), 0, dailyIndex_);
  }
}

int ViewState::nextIndex() const {
  return min(viewIndex_ + 1, dailyIndex_);
}

int ViewState::previousIndex() const {
  return max(viewIndex_ - 1, 0);
}

void ViewState::moveTo(int index) {
  viewIndex_ = index;
  prefs_.putInt(NVS_KEY_VIEW, viewIndex_);
}
