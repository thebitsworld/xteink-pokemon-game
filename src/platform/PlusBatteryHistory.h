#pragma once

#include <BatteryHistory.h>

#include <cstdint>
#include <vector>

// Metalio Plus: the battery history behind the battery page's "since last charge" totals and chart
// (lib/PlusBattery/BatteryHistory.h has the format and the arithmetic). One line in /.crosspoint/battery-history.csv
// at each start-up, every few minutes while awake and before each sleep; trimmed to about the last week. Does nothing
// where plus_battery::supported() is false or the clock is not set.
namespace plus_battery_history {

// Start-up: afterStandby = the standby kept the chip running (Power woke it), else a cold start. Not for Desk's
// battery ticks (one a minute).
void onBoot(bool afterStandby);
// From the main loop: a sample every battery_history::SAMPLE_PERIOD_S. storageFree = nothing else owns the card.
void tick(bool storageFree);
// Before the card goes down for a sleep (standby or power-off).
void onSleep();

// The samples from `since` on (unix time), oldest first. False when there is no history.
bool load(std::vector<battery_history::Sample>& out, uint32_t since);

}  // namespace plus_battery_history
