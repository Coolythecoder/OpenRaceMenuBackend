# SPDX-License-Identifier: GPL-3.0-or-later
"""Run both production FOMOD layouts through the native parser with disposable files."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bundle_preview
import fomod
from InstallTests import fomod_inputs
import vortex


class VortexTests(unittest.TestCase):
    def test_installers(self):
        with TemporaryDirectory(prefix="orm test ") as tmp:
            root = Path(tmp)
            version = bundle_preview.VERSION
            _, bridges = fomod_inputs(root, version)
            desktop = root / fomod.installer_name(version)
            with patch.dict("os.environ", {"ORM_VORTEX_NATIVE": str(root / "absent.node")}):
                with self.assertRaisesRegex(RuntimeError, "ORM_VORTEX_NATIVE"):
                    fomod.build_installer(root, version, bridges)
                self.assertFalse(desktop.exists())
            fomod.build_installer(root, version, bridges)
            with ZipFile(desktop) as z:
                files = fomod.payload(z)
            bundle_preview.configure(files)
            for name in fomod.PLUGINS:
                files["VR/" + name] = b"vr"
            combined = root / "combined.zip"

            def validate(xml):
                with ZipFile(combined, "w") as archive:
                    for name, data in files.items():
                        archive.writestr(name, xml if name == bundle_preview.CONFIG else data)
                return vortex.validate(combined, combined=True)

            config = files[bundle_preview.CONFIG]
            self.assertEqual(validate(config), 17)
            # A Python XML parser accepts this declaration. Vortex's decoded
            # script validation used to fail at line 1, position 39.
            with self.assertRaisesRegex(RuntimeError, "Xml|XML"):
                validate(b"<?xml version='1.0' encoding='utf-8'?>\n" + config)
            with self.assertRaisesRegex(ValueError, "Incorrect or duplicate Vortex copies"):
                validate(config.replace(b'destination=""', b'destination="Wrong"', 1))


if __name__ == "__main__":
    unittest.main()
