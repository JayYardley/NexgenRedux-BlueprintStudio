#!/usr/bin/env python3
import tempfile
from pathlib import Path
import unittest
import tomllib
from types import SimpleNamespace
from xemu_renderdoc_inventory import inventory
from xemu_evidence import config_text, summarize, validate_plan, image_evidence, digest, compare_baseline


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

    def test_baseline_comparison(self):
        def frame(name, pixel="a", width=640):
            return {"checkpoint": name, "width": width, "height": 480,
                    "pixel_sha256": pixel * 64}
        base = {"schema": "redux-xemu-evidence-v1", "status": "visual_evidence_collected",
                "ram_mib": 64, "renderer": "OPENGL", "emulator_sha256": "same",
                "frames": [frame("boot"), frame("menu")]}
        self.assertTrue(compare_baseline(base, base)["all_exact"])
        observed = dict(base, frames=[frame("boot", "b"), frame("extra")])
        result = compare_baseline(observed, base)
        self.assertFalse(result["all_exact"])
        self.assertFalse(result["guest_boot_verified"])
        self.assertEqual([row["status"] for row in result["checkpoints"]],
                         ["pixels_changed", "unexpected_checkpoint", "missing_checkpoint"])
        with self.assertRaises(ValueError):
            compare_baseline(dict(base, ram_mib=128), base)
        with self.assertRaises(ValueError):
            compare_baseline(base, dict(base, frames=[frame("boot"), frame("boot")]))

    def test_renderdoc_guest_marker_inventory(self):
        def action(name, event, children=()):
            return SimpleNamespace(GetName=lambda _: name, eventId=event, children=children)
        texture = SimpleNamespace(resourceId=7, width=640, height=480, depth=1,
                                  arraysize=1, mips=1, format=SimpleNamespace(Name=lambda: "RGBA8"),
                                  creationFlags="ColorTarget")
        ctrl = SimpleNamespace(GetStructuredFile=lambda: None,
                               GetRootActions=lambda: [action("frame", 1, [action("NV097_DRAW", 2)])],
                               GetTextures=lambda: [texture],
                               GetUsage=lambda _: [SimpleNamespace(usage="ColorTarget")] * 2)
        report = inventory(ctrl)
        self.assertTrue(report["guest_marker_present"])
        self.assertFalse(report["guest_boot_verified"])
        self.assertEqual(report["textures"][0]["usage_counts"], {"ColorTarget": 2})
        ctrl.GetRootActions = lambda: [action("host UI", 1)]
        self.assertFalse(inventory(ctrl)["guest_marker_present"])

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
