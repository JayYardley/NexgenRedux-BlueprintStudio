#!/usr/bin/env python3
import tempfile
from pathlib import Path
import unittest
import tomllib
from xemu_evidence import config_text, summarize, validate_plan, image_evidence, digest


class EvidenceTests(unittest.TestCase):
    def test_private_configuration(self):
        files = {"bootrom_path": '/local/path with "quotes"/mcpx.bin',
                 "hdd_path": "/local/hdd.qcow2"}
        config = tomllib.loads(config_text(files, "/temp/shots", 64, "OPENGL"))
        self.assertEqual(config["sys"]["files"], files)
        self.assertEqual(config["sys"]["mem_limit"], "64")
        self.assertFalse(config["net"]["enable"])
        self.assertFalse(config["general"]["show_welcome"])
        self.assertEqual(config["general"]["screenshot_dir"], "/temp/shots")

    def test_plan(self):
        self.assertEqual(validate_plan([{"name": "boot", "wait": 1}]),
                         [{"name": "boot", "wait": 1, "keys": []}])
        for plan in ([{"name": "../escape"}], [{"name": "a"}, {"name": "a"}],
                     [{"name": "a", "keys": ["F12"]}], [{"name": "a", "wait": float("nan")}],
                     [{"name": "a", "wait": True}], [{"name": "a", "wait": 121}],
                     [{"name": str(i), "wait": 120} for i in range(3)]):
            with self.subTest(plan=plan), self.assertRaises(ValueError):
                validate_plan(plan)

    def test_evidence_classification(self):
        black = {"near_black": True, "flat": True, "pixel_sha256": "a"}
        flat = {"near_black": False, "flat": True, "pixel_sha256": "b"}
        varied = {"near_black": False, "flat": False, "pixel_sha256": "c"}
        self.assertEqual(summarize([]), "capture_failed")
        self.assertEqual(summarize([black]), "suspected_black_screen")
        self.assertEqual(summarize([black, flat]), "suspected_flat_screen")
        self.assertEqual(summarize([varied, varied]), "unchanged_frames_review")
        self.assertEqual(summarize([black, varied]), "visual_evidence_collected")

    def test_png(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Pillow only required on evidence runner")
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "test.png"
            image = Image.new("RGB", (32, 32), (0, 0, 0))
            image.save(path)
            evidence = image_evidence(path)
            self.assertTrue(evidence["near_black"])
            self.assertTrue(evidence["flat"])
            self.assertEqual(evidence["sha256"], digest(path))
            image.paste((255, 255, 255), (0, 0, 16, 16))
            image.save(path)
            evidence = image_evidence(path)
            self.assertFalse(evidence["near_black"])
            self.assertFalse(evidence["flat"])
            self.assertEqual(evidence["width"], 32)
            self.assertAlmostEqual(evidence["near_black_fraction"], .75)


if __name__ == "__main__":
    unittest.main()
