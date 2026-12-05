# Third-party notices

This project is built from the MIT-licensed [CrossInk](https://github.com/uxjulia/CrossInk) firmware, which is based on the MIT-licensed [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). The inherited [MIT License](LICENSE) remains with the firmware source.

[Joshua Miller's CrossPoint Reader Companion](https://github.com/JoshuaMillerCode/crosspoint-reader-companion), also MIT-licensed, inspired the reading-companion behavior.

The X4 Pro Game Boy emulator uses [Peanut-GB](https://github.com/deltabeard/Peanut-GB) by Mahyar Koshkouei (MIT, with parts from SameBoy by Lior Halphon; see `lib/PeanutGB/src/peanut_gb.h`), and its game screen started from the MIT-licensed [Ink-boy](https://github.com/hellominecraft913-dev/Ink-boy) CrossInk fork.

Bluetooth on the X4 Pro uses [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) by h2zero (Apache License 2.0, downloaded at build time) through the FreeInk SDK's BleKeyboardHost; reading a controller in the Game Boy follows Ink-boy. On the X3/X4, `scripts/patch_arduino_ble_controller.py` and the Bluetooth SDK settings come from the MIT-licensed [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) 2.0.

Metalio E-Ink4 Plus support comes from [thebitsworld/reader](https://github.com/thebitsworld/reader). Its panel library `freeink-sdk/libs/display/EpdiyLcd` contains a modified copy of [epdiy](https://github.com/vroland/epdiy) v2.0.0 under the GNU LGPL 3.0 or later (see `src/epdiy/COPYING.LESSER` and `src/epdiy/MODIFICATIONS.md` there); its glue code is Apache-2.0. Bluetooth headphones on the Plus use the reply parser of [EchoPoint](https://github.com/hva-org/echopoint) (MIT, `lib/MetalioBtModule`) and follow its timings for the Bluetooth audio chip.

The Plus audiobook player decodes MP3 with [minimp3](https://github.com/lieff/minimp3) by lieff (CC0 1.0, `third_party/minimp3`) and changes the speed with [Sonic](https://github.com/waywardgeek/sonic) by Bill Cox (Apache License 2.0, `third_party/sonic`); its MP3 frame reader (`lib/Audiobook`) and speed pipeline (`third_party/ReadAloudText/PcmPipeline`) come from [EchoPoint](https://github.com/hva-org/echopoint) (MIT).

USB-C earbuds on the Plus link IDF's USB Host library, with its `enum.c` rebuilt from [esp-usb](https://github.com/espressif/esp-usb) 1.5.0 (Espressif, Apache License 2.0, `third_party/esp_usb_enum`, enumeration buffer enlarged). The approach (charger OTG boost, port switch, USB Audio Class host) follows [mzhBIT/MyPaperS31](https://github.com/mzhBIT/MyPaperS31)'s documentation; no code was copied from it.

Artwork provenance:

- Pokémon menu sprites: [PokeAPI Sprites](https://github.com/PokeAPI/sprites), revision `4bc9d60186fe2e499ee2f3d4d1b796806cb99a67`
- Evolution-stone sprites: [PokéSprite](https://github.com/msikma/pokesprite), revision `c5aaa610ff2acdf7fd8e2dccd181bca8be9fcb3e`
- Pokédex cards: [dmellok / u/xDaftTurtle](https://github.com/dmellok), shared in [this Reddit thread](https://www.reddit.com/r/XTEINK/comments/1ve0pr4/comment/p1lpy0w/?context=3) and created with [Tesserae](https://github.com/dmellok/tesserae)

PokeAPI Sprites states that its repository is CC0 while separately noting that Pokémon image content belongs to The Pokémon Company and is not rights-cleared by the repository. PokéSprite applies MIT to its code and non-art materials while identifying the sprite artwork as © Nintendo/Creatures Inc./GAME FREAK Inc. The Pokédex-card download did not include an explicit redistribution license.

See [Rights and attribution](RIGHTS_AND_ATTRIBUTION.md) for the project disclaimer and removal process.
