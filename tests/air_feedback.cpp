#include <cassert>
#include <cstdio>
#include "../firmware/ATMOS_02F/AirFeedback.h"

static void compareFreshSamples(uint32_t start) {
    VentComparison check;
    check.start(start, 0);
    assert(check.state == VentComparison::Idle);
    check.start(start, 1200);
    check.start(start + 1000, 1150);
    assert(check.before == 1200 && check.started == start);

    check.observe(start + 299999, true, 950);
    check.observe(start + 300000, false, 920);
    check.observe(start + 300001, true, 0);
    assert(check.state == VentComparison::Running);
    check.observe(start + 305000, true, 900);
    assert(check.state == VentComparison::Complete && check.after == 900);
    check.observe(start + 310000, true, 820);
    assert(check.after == 900);
}

static void missingAndRetry() {
    VentComparison check;
    check.start(0, 1000);
    check.observe(312001, true, 880);
    assert(check.state == VentComparison::Missing && check.after == 0);
    check.start(320000, 800);
    check.observe(632000, true, 760);
    assert(check.state == VentComparison::Complete && check.after == 760);
}

static void tipTiming() {
    AirTips tips;
    tips.update(0, 1, false, true);
    tips.update(119999, 1, false, true);
    assert(tips.visible == -1);
    tips.update(120000, 1, false, false);
    assert(tips.visible == -1);
    tips.update(120001, 1, false, true);
    assert(tips.visible == 1);
    tips.update(124001, 1, false, true);
    assert(tips.visible == -1);

    tips.update(130000, -1, true, true);
    tips.update(250000, -1, true, true);
    assert(tips.delivered == -1);
    tips.update(260000, 2, false, true);
    tips.update(1920000, 2, false, true);
    assert(tips.visible == -1);
    tips.update(1920001, 2, false, true);
    assert(tips.visible == 2);
}

int main() {
    compareFreshSamples(0);
    compareFreshSamples(UINT32_MAX - 200000U);  // millis() wraps during the check
    missingAndRetry();
    tipTiming();
    std::puts("PASS: ventilation, rollover, missing samples, air tips");
}
