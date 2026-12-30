#include <gtest/gtest.h>

#include "NetHandover.h"

using desk::NetHandover;

TEST(NetHandover, JobEndingUnderAnOpenDeskLeavesNothingToTurnOff) {
  NetHandover net;
  net.jobStarted();
  EXPECT_TRUE(net.jobRunning());
  EXPECT_FALSE(net.turnOffNow(false));
  net.jobEnded(false);
  EXPECT_FALSE(net.busy());
  EXPECT_FALSE(net.turnOffNow(false));
}

TEST(NetHandover, LateJobIsTurnedOffOnceWhenNobodyUsesWifi) {
  NetHandover net;
  net.jobStarted();
  EXPECT_FALSE(net.turnOffNow(false));  // still downloading
  net.jobEnded(true);
  EXPECT_TRUE(net.busy());  // Bluetooth still waits
  EXPECT_TRUE(net.turnOffNow(false));
  EXPECT_FALSE(net.busy());
  EXPECT_FALSE(net.turnOffNow(false));
}

TEST(NetHandover, ScreenThatTookWifiBeforeTheJobEndedKeepsIt) {
  NetHandover net;
  net.jobStarted();
  EXPECT_FALSE(net.turnOffNow(true));
  net.jobEnded(true);
  EXPECT_FALSE(net.turnOffNow(true));
  EXPECT_FALSE(net.turnOffNow(true));
  // That screen closed and may have left Wi-Fi on because it found it on.
  EXPECT_TRUE(net.turnOffNow(false));
}

TEST(NetHandover, ScreenThatOpenedAndClosedMeanwhileDoesNotStopTheTurnOff) {
  NetHandover net;
  net.jobStarted();
  EXPECT_FALSE(net.turnOffNow(true));
  EXPECT_FALSE(net.turnOffNow(false));
  net.jobEnded(true);
  EXPECT_TRUE(net.turnOffNow(false));
}

TEST(NetHandover, DeskOpenedAgainTakesWifiOver) {
  NetHandover net;
  net.jobStarted();
  EXPECT_FALSE(net.takeOver());  // the old job still runs: the new Desk waits for it
  EXPECT_TRUE(net.jobRunning());
  net.jobEnded(true);
  EXPECT_FALSE(net.turnOffNow(true));  // Desk is open
  EXPECT_TRUE(net.takeOver());
  EXPECT_FALSE(net.takeOver());
  EXPECT_FALSE(net.busy());
  net.jobStarted();  // the new Desk's own job, on the same Wi-Fi
  net.jobEnded(false);
  EXPECT_FALSE(net.turnOffNow(false));
}

TEST(NetHandover, NothingIsTurnedOffUnderANewerJob) {
  NetHandover net;
  net.jobStarted();
  net.jobEnded(true);
  net.jobStarted();
  EXPECT_FALSE(net.turnOffNow(false));
  net.jobEnded(false);
  EXPECT_TRUE(net.turnOffNow(false));
}
