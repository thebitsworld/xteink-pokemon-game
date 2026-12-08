#include "HalTiltSensor.h"

#include <Logging.h>

#include <cmath>

HalTiltSensor halTiltSensor;  // Singleton instance

bool HalTiltSensor::readGyro(float& gx, float& gy, float& gz) const {
  Imu::Sample sample;
  if (!_sdkImu.read(sample)) return false;
  gx = sample.gx;
  gy = sample.gy;
  gz = sample.gz;
  return true;
}

// Accelerometer-only: angles in the portrait frame from gravity, their change per second as the "gyro" rates the
// flick detector expects (gx = left/right roll, gy = forward/back pitch), and the screen-plane gravity's quarter.
bool HalTiltSensor::readAccelRates(float& gx, float& gy, const unsigned long now) {
  Imu::Sample s;
  if (!_sdkImu.read(s)) return false;
  // Board frame (SensorsConfig mount correction applied): ax toward the portrait right edge, ay toward the top edge,
  // az out of the screen; at rest the vector points up.
  const float inPlane = sqrtf(s.ax * s.ax + s.ay * s.ay);
  // Auto-rotate: the screen must stand at least ~35 degrees from flat and one axis must clearly lead.
  int8_t quarter = -1;
  if (inPlane > 0.55f) {
    if (fabsf(s.ay) > fabsf(s.ax) * 1.4f)
      quarter = s.ay > 0 ? CrossPointOrientation::PORTRAIT : CrossPointOrientation::INVERTED;
    else if (fabsf(s.ax) > fabsf(s.ay) * 1.4f)
      quarter = s.ax > 0 ? CrossPointOrientation::LANDSCAPE_CCW : CrossPointOrientation::LANDSCAPE_CW;
  }
  _gravityOrientation = quarter;

  const float roll = atan2f(s.ax, fabsf(s.az) + 0.05f) * 57.29578f;
  const float pitch = atan2f(s.ay, fabsf(s.az) + 0.05f) * 57.29578f;
  if (!_haveAngles || now - _anglesMs > 500) {
    _rollDeg = roll, _pitchDeg = pitch, _anglesMs = now, _haveAngles = true;
    gx = gy = 0;
    return true;
  }
  const float dt = (now - _anglesMs) / 1000.0f;
  // Light smoothing: hand shake reads as a few hundred deg/s in one 50 ms step otherwise.
  const float nr = _rollDeg + 0.6f * (roll - _rollDeg);
  const float np = _pitchDeg + 0.6f * (pitch - _pitchDeg);
  gx = dt > 0 ? (nr - _rollDeg) / dt : 0;
  gy = dt > 0 ? (np - _pitchDeg) / dt : 0;
  _rollDeg = nr, _pitchDeg = np, _anglesMs = now;
  return true;
}

bool HalTiltSensor::wasRotated(uint8_t& orientation) {
  if (!_orientationEvent) return false;
  _orientationEvent = false;
  orientation = _eventOrientation;
  return true;
}

bool HalTiltSensor::debugSample(float& ax, float& ay, float& az) const {
  Imu::Sample s;
  if (!_available || !_sdkImu.read(s)) return false;
  ax = s.ax, ay = s.ay, az = s.az;
  return true;
}

void HalTiltSensor::begin() {
#ifdef FORCE_TILT_SENSOR_AVAILABLE
  _available = true;
  _isAwake = false;
  _initMs = millis();
  _lastPollMs = millis();
  LOG_INF("GYR", "Tilt sensor override active via build flag");
  return;
#endif

  _available = false;
  if (!_sdkImu.begin()) {
    LOG_ERR("GYR", "SDK IMU not found");
    return;
  }
  // Stand by even accelerometer-only parts; they cannot drive gyro page turns.
  if (!_sdkImu.sleep()) LOG_ERR("GYR", "IMU standby failed");
  _available = _sdkImu.hasGyroscope();
#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: the Plus's SC7A20H has no gyroscope; tilt and auto-rotate run on its accelerometer.
  if (!_available) _available = _accelOnly = true;
#endif
  if (!_available) {
    LOG_INF("GYR", "IMU has no gyroscope");
    return;
  }
  _initMs = millis();
  _lastPollMs = millis();
  LOG_INF("GYR", "SDK IMU initialized");
}

bool HalTiltSensor::wake() {
  if (!_available) {
    return false;
  }

  if (!_sdkImu.wake()) {
    LOG_ERR("GYR", "IMU wake failed");
    return false;
  }

  _lastPollMs = millis();
  _lastTiltMs = millis();
  _wakeMs = millis();
  _isAwake = true;
  return true;
}

bool HalTiltSensor::deepSleep() {
  if (!_available) {
    return false;
  }

  if (!_sdkImu.sleep()) {
    LOG_ERR("GYR", "IMU sleep failed");
    return false;
  }

  clearPendingEvents();
  _inTilt = false;
  _isAwake = false;
  return true;
}

void HalTiltSensor::update(const uint8_t enabled, const uint8_t direction, const uint8_t orientation,
                           const bool inReader, const uint8_t sensitivity, const bool autoRotate) {
  if (!_available) {
    return;
  }

  const bool tiltOn = enabled != CrossPointTiltPageTurn::TILT_OFF;
  const bool rotateOn = autoRotate && _accelOnly;
  const bool shouldBeAwake = (tiltOn || rotateOn) && inReader;

  // State machine: keep the sensor awake only while tilt is enabled in a reader.
  if (shouldBeAwake && !_isAwake) {
    _isAwake = wake();
    return;
  } else if (!shouldBeAwake && _isAwake) {
    _isAwake = !deepSleep();
    return;
  }

  // If disabled or outside a reader, skip polling and avoid unnecessary I2C traffic.
  if (!shouldBeAwake) {
    return;
  }

  const unsigned long now = millis();
  // Stabilization: discard readings during gyro startup transient
  if ((now - _wakeMs) < WAKE_STABILIZE_MS) {
    return;
  }

  if ((now - _lastPollMs) < POLL_INTERVAL_MS) {
    return;
  }
  _lastPollMs = now;

  float gx, gy, gz = 0;
  if (_accelOnly) {
    if (!readAccelRates(gx, gy, now)) return;
    if (rotateOn) {
      const int8_t q = _gravityOrientation;
      if (q < 0 || q == static_cast<int8_t>(orientation)) {
        _candidateOrientation = -1;
      } else if (q != _candidateOrientation) {
        _candidateOrientation = q;
        _candidateSinceMs = now;
      } else if (now - _candidateSinceMs >= ORIENTATION_STABLE_MS) {
        _orientationEvent = true;
        _eventOrientation = static_cast<uint8_t>(q);
        _candidateOrientation = -1;
        _lastTiltMs = now;  // a turn of the device is not a page flick
        _inTilt = true;
        _hadActivity = true;
        LOG_INF("GYR", "Auto-rotate to %d", q);
      }
    }
    if (!tiltOn) return;
    // While the device is being turned, its angles swing: no page turns until it settles.
    if (_candidateOrientation >= 0) return;
  } else if (!readGyro(gx, gy, gz)) {
    return;
  }

  // Map the gyro axis to the selected gesture based on reader orientation.
  // On the X3 PCB: X axis = left/right in portrait, Y axis = left/right in landscape.
  const bool forwardBack = direction == CrossPointTiltPageTurnDirection::TILT_FORWARD_BACK ||
                           direction == CrossPointTiltPageTurnDirection::TILT_FORWARD_BACK_INVERTED;
  const bool inverted = direction == CrossPointTiltPageTurnDirection::TILT_LEFT_RIGHT ||
                        direction == CrossPointTiltPageTurnDirection::TILT_FORWARD_BACK_INVERTED;
  float tiltAxis;
  switch (orientation) {
    case CrossPointOrientation::PORTRAIT:
      tiltAxis = forwardBack ? gy : gx;
      break;
    case CrossPointOrientation::INVERTED:
      tiltAxis = forwardBack ? -gy : -gx;
      break;
    case CrossPointOrientation::LANDSCAPE_CW:
      tiltAxis = forwardBack ? gx : -gy;
      break;
    case CrossPointOrientation::LANDSCAPE_CCW:
      tiltAxis = forwardBack ? -gx : gy;
      break;
    default:
      tiltAxis = forwardBack ? gy : gx;
      break;
  }
  if (inverted) {
    tiltAxis = -tiltAxis;
  }

  // Keep Normal's existing board calibration. Low stays below the Sticky's
  // ±245 dps range; High accepts gentler flicks without changing rearm/cooldown.
  float rateThreshold = RATE_THRESHOLD_DPS;
  if (sensitivity == TiltSensitivity::LOW_SENSITIVITY) rateThreshold *= 1.15f;
  if (sensitivity == TiltSensitivity::HIGH_SENSITIVITY) rateThreshold *= 0.75f;

  if (_inTilt) {
    // Wait for device to return to neutral before allowing next trigger
    if (fabsf(tiltAxis) < NEUTRAL_RATE_DPS) {
      _inTilt = false;
    }
  } else {
    // Check for new tilt gesture (with cooldown)
    if ((now - _lastTiltMs) >= COOLDOWN_MS) {
      if (tiltAxis > rateThreshold) {
        _tiltForwardEvent = true;
        _hadActivity = true;
        _inTilt = true;
        _lastTiltMs = now;
        LOG_INF("GYR", "Forward Trigger=(%.1f) dps", tiltAxis);
      } else if (tiltAxis < -rateThreshold) {
        _tiltBackEvent = true;
        _hadActivity = true;
        _inTilt = true;
        _lastTiltMs = now;
        LOG_INF("GYR", "Backward Trigger=(%.1f) dps", tiltAxis);
      }
    }
  }
}

bool HalTiltSensor::wasTiltedForward() {
  const bool val = _tiltForwardEvent;
  _tiltForwardEvent = false;
  return val;
}

bool HalTiltSensor::wasTiltedBack() {
  const bool val = _tiltBackEvent;
  _tiltBackEvent = false;
  return val;
}

bool HalTiltSensor::hadActivity() {
  const bool val = _hadActivity;
  _hadActivity = false;
  return val;
}

void HalTiltSensor::clearPendingEvents() {
  _tiltForwardEvent = false;
  _tiltBackEvent = false;
  _hadActivity = false;
  // Intentionally preserve _inTilt so a held tilt doesn't retrigger on next poll
}
