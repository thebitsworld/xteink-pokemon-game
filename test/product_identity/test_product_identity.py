#!/usr/bin/env python3

import re
import unittest
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]


class ProductIdentityTest(unittest.TestCase):
    def test_inkdex_is_the_product_name(self) -> None:
        app_version = (REPO_ROOT / "lib" / "AppVersion" / "AppVersion.h").read_text(
            encoding="utf-8"
        )

        self.assertIn("#ifndef CROSSINK_PRODUCT_NAME", app_version)
        self.assertIn("#if defined(CROSSINK_PRODUCT_XTEINK_POKEMON)", app_version)
        self.assertNotIn("Xteink Pokemon", app_version)
        self.assertIn('#define CROSSINK_PRODUCT_NAME "Inkdex"', app_version)
        self.assertNotIn('#define CROSSINK_PRODUCT_NAME "CrossInk"', app_version)

    def test_pokemon_x3_overrides_the_product_name(self) -> None:
        platformio = (REPO_ROOT / "platformio.ini").read_text(encoding="utf-8")
        match = re.search(
            r"^\[env:pokemon-x3\]\s*$\n(?P<section>.*?)(?=^\[|\Z)",
            platformio,
            flags=re.MULTILINE | re.DOTALL,
        )

        self.assertIsNotNone(match, "platformio.ini is missing [env:pokemon-x3]")
        self.assertIn("-DCROSSINK_PRODUCT_XTEINK_POKEMON=1", match.group("section"))
        self.assertNotIn("-DCROSSINK_PRODUCT_NAME=", match.group("section"))

    def test_settings_footer_uses_the_configured_product_name(self) -> None:
        settings = (
            REPO_ROOT / "src" / "activities" / "settings" / "SettingsActivity.cpp"
        ).read_text(encoding="utf-8")

        build_info = (REPO_ROOT / "src" / "util" / "BuildInfo.cpp").read_text(
            encoding="utf-8"
        )

        self.assertIn("const std::string label = AppVersion::versionLabel();", settings)
        self.assertIn('CROSSINK_PRODUCT_NAME " " CROSSINK_VERSION', build_info)
        self.assertNotIn('"CrossInk " CROSSINK_VERSION', build_info)


if __name__ == "__main__":
    unittest.main()
