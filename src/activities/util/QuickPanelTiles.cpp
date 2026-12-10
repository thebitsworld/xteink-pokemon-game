#include "QuickPanelTiles.h"

#include <CrossInkHalFrontlight.h>
#include <HalTiltSensor.h>

#include "platform/PlusAudio.h"

bool quickTileAvailable(const QuickTileKind kind) {
  switch (kind) {
    case QuickTileKind::Bluetooth:
#if CROSSINK_BLUETOOTH
      return true;
#else
      return false;
#endif
    case QuickTileKind::AutoRotate:
#if FREEINK_DEVICE_METALIO_PLUS
      return halTiltSensor.isAvailable();
#else
      return false;
#endif
    case QuickTileKind::Light:
      return Frontlight.present();
    case QuickTileKind::Sound:
      return plusaudio::available();
    case QuickTileKind::Wifi:
    case QuickTileKind::Rotate:
    case QuickTileKind::Touch:
    case QuickTileKind::Dark:
      return true;
    case QuickTileKind::Count:
      break;
  }
  return false;
}

StrId quickTileLabel(const QuickTileKind kind) {
  switch (kind) {
    case QuickTileKind::Wifi:
      return StrId::STR_WIFI_RADIO;
    case QuickTileKind::Bluetooth:
      return StrId::STR_BLUETOOTH;
    case QuickTileKind::AutoRotate:
      return StrId::STR_QP_AUTO_ROTATE;
    case QuickTileKind::Rotate:
      return StrId::STR_QP_ROTATE;
    case QuickTileKind::Touch:
      return StrId::STR_QP_TOUCH;
    case QuickTileKind::Dark:
      return StrId::STR_QP_DARK;
    case QuickTileKind::Light:
      return StrId::STR_QP_LIGHT;
    case QuickTileKind::Sound:
    case QuickTileKind::Count:
      break;
  }
  return StrId::STR_QP_HEADSET;
}
