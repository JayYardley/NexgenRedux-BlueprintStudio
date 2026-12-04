#!/usr/bin/env python3
"""Unattended xemu visual evidence on a private Linux virtual display.

No Xbox firmware or HDD image is distributed. Requires xemu, xvfb-run,
xdotool and Pillow. Uses the native F12 screenshot, not the host desktop.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def config_text(files, screenshot_dir, ram, renderer):
    def quote(value):
        return json.dumps(str(value), ensure_ascii=False)
    return "\n".join([
        "[general]", "show_welcome = false",
        "screenshot_dir = " + quote(screenshot_dir), "skip_boot_anim = true",
        "[general.updates]", "check = false",
        "[net]", "enable = false",
        "[sys]", 'mem_limit = "' + str(ram) + '"', 'avpack = "hdtv"',
        "[sys.files]",
        *[key + " = " + quote(value) for key, value in files.items()],
        "[display]", 'renderer = "' + renderer + '"',
        "[display.quality]", "surface_scale = 1",
        "[display.ui]", "show_notifications = false", "show_menubar = false",
        "",
    ])


def validate_plan(raw):
    if not isinstance(raw, list) or not 1 <= len(raw) <= 20:
        raise ValueError("Provide 1–20 capture checkpoints.")
    names = set()
    result = []
    for row in raw:
        if not isinstance(row, dict) or set(row) - {"name", "wait", "keys"}:
            raise ValueError("Unknown checkpoint field.")
        name, wait, keys = row.get("name"), row.get("wait", 0), row.get("keys", [])
        if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,40}", name) or name in names:
            raise ValueError("Checkpoint names must be unique safe filenames.")
        if type(wait) not in (float, int) or not 0 <= wait <= 120:
            raise ValueError("Checkpoint wait must be 0–120 seconds.")
        if not isinstance(keys, list) or len(keys) > 20 or any(
            not isinstance(k, str) or not re.fullmatch(r"(?:[a-z]|[0-9]|Return|Escape|Up|Down|Left|Right|Tab|space)", k)
            for k in keys
        ):
            raise ValueError("Use only supported keyboard/controller keys.")
        names.add(name)
        result.append({"name": name, "wait": wait, "keys": keys})
    if sum(row["wait"] for row in result) > 300:
        raise ValueError("Total checkpoint delay must not exceed 300 seconds.")
    return result


def image_evidence(path):
    from PIL import Image, ImageStat
    with Image.open(path) as image:
        if image.format != "PNG":
            raise ValueError("Expected native PNG screenshot.")
        image.load()
        if not 1 <= image.width <= 4096 or not 1 <= image.height <= 4096:
            raise ValueError("Unexpected screenshot dimensions.")
        rgb = image.convert("RGB")
        extrema = rgb.getextrema()
        gray = rgb.convert("L")
        histogram = gray.histogram()
        dark = sum(histogram[:8]) / (image.width * image.height)
        return {"width": image.width, "height": image.height,
                "sha256": digest(path), "pixel_sha256": hashlib.sha256(rgb.tobytes()).hexdigest(),
                "mean_rgb": [round(v, 3) for v in ImageStat.Stat(rgb).mean],
                "near_black_fraction": round(dark, 6),
                "near_black": dark >= .995,
                "flat": all(lo == hi for lo, hi in extrema)}


def summarize(frames):
    if not frames:
        return "capture_failed"
    if all(frame["near_black"] for frame in frames):
        return "suspected_black_screen"
    if all(frame["flat"] for frame in frames):
        return "suspected_flat_screen"
    if len(frames) > 1 and len({frame["pixel_sha256"] for frame in frames}) == 1:
        return "unchanged_frames_review"
    return "visual_evidence_collected"


def compare_baseline(report, baseline):
    """Compare against an operator-reviewed run without claiming guest boot."""
    if not isinstance(baseline, dict) or baseline.get("schema") != "redux-xemu-evidence-v1":
        raise ValueError("Expected a Redux xemu evidence report as baseline.")
    if baseline.get("status") != "visual_evidence_collected":
        raise ValueError("Baseline must contain successful visual evidence.")
    for key in ("ram_mib", "renderer", "emulator_sha256"):
        if not report.get(key) or report[key] != baseline.get(key):
            raise ValueError("Baseline environment differs: " + key)
    def checkpoints(data):
        frames = data.get("frames")
        if not isinstance(frames, list) or not 1 <= len(frames) <= 20:
            raise ValueError("Invalid baseline checkpoint list.")
        result = {}
        for frame in frames:
            if not isinstance(frame, dict):
                raise ValueError("Invalid baseline checkpoint.")
            name = frame.get("checkpoint")
            pixel_hash = frame.get("pixel_sha256")
            if (not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,40}", name)
                    or name in result or not isinstance(pixel_hash, str)
                    or not re.fullmatch(r"[0-9a-f]{64}", pixel_hash)
                    or any(type(frame.get(k)) is not int or not 1 <= frame[k] <= 4096
                           for k in ("width", "height"))):
                raise ValueError("Invalid baseline checkpoint metadata.")
            result[name] = frame
        return result
    expected, observed = checkpoints(baseline), checkpoints(report)
    comparisons = []
    for name in sorted(expected.keys() | observed.keys()):
        old, new = expected.get(name), observed.get(name)
        if old is None or new is None:
            status = "unexpected_checkpoint" if old is None else "missing_checkpoint"
        elif (old["width"], old["height"]) != (new["width"], new["height"]):
            status = "dimensions_changed"
        elif old["pixel_sha256"] == new["pixel_sha256"]:
            status = "exact_pixel_match"
        else:
            status = "pixels_changed"
        comparisons.append({"checkpoint": name, "status": status})
    return {"baseline_revision": baseline.get("revision"),
            "baseline_iso_sha256": baseline.get("iso_sha256"),
            "all_exact": all(row["status"] == "exact_pixel_match" for row in comparisons),
            "checkpoints": comparisons, "guest_boot_verified": False}


def process_alive(process):
    if process.poll() is not None:
        raise RuntimeError("xemu exited before capture (exit %s)." % process.returncode)


def wait_live(process, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        process_alive(process)
        time.sleep(min(.25, max(0, end - time.monotonic())))
    process_alive(process)


def command(*args, **kwargs):
    return subprocess.run(args, check=True, timeout=10, **kwargs)


def wait_window(process):
    end = time.monotonic() + 35
    while time.monotonic() < end:
        process_alive(process)
        result = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "xemu"],
                                capture_output=True, text=True, timeout=5)
        windows = result.stdout.split()
        if result.returncode == 0 and len(windows) == 1 and windows[0].isdigit():
            command("xdotool", "windowfocus", windows[0])
            return
        time.sleep(.5)
    raise RuntimeError("No unique visible xemu window on the private display.")


def screenshot(process, directory, destination):
    # Never accept a stale screenshot from a previous checkpoint.
    existing = set(directory.glob("*.png"))
    command("xdotool", "key", "F12")
    deadline = time.monotonic() + 12
    while time.monotonic() < deadline:
        process_alive(process)
        candidates = set(directory.glob("*.png")) - existing
        if len(candidates) > 1:
            raise RuntimeError("Ambiguous native screenshot output.")
        if candidates:
            candidate = next(iter(candidates))
            try:
                evidence = image_evidence(candidate)
            except (OSError, ValueError):
                time.sleep(.25)
                continue
            shutil.copyfile(candidate, destination)
            evidence["file"] = destination.name
            evidence["capture_source"] = "xemu_native_f12"
            return evidence
        time.sleep(.25)
    raise RuntimeError("Native F12 produced no readable screenshot; renderer or hotkey unsupported.")


def run(options):
    out = options.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    report = {"schema": "redux-xemu-evidence-v1", "status": "capture_failed",
              "ram_mib": options.ram, "renderer": options.renderer,
              "frames": [], "guest_boot_verified": False, "hardware_verified": False,
              "texture_capture": "not_collected", "revision": options.revision}
    process = None
    try:
        from PIL import Image  # verify dependency before starting emulator
        del Image
        for tool in ("xvfb-run", "xdotool"):
            if not shutil.which(tool):
                raise RuntimeError("Missing Linux prerequisite: " + tool)
        if os.environ.get("REDUX_XEMU_PRIVATE_DISPLAY") != "1":
            raise RuntimeError("Launch through the private-display entrypoint.")
        iso = options.iso.resolve(strict=True)
        if not iso.is_file():
            raise ValueError("ISO must be a file.")
        report["iso_sha256"] = digest(iso)
        plan = validate_plan(json.loads(options.plan.read_text(encoding="utf-8")) if options.plan else [
            {"name": "boot", "wait": 25}, {"name": "settled", "wait": 15},
            {"name": "later", "wait": 10}])
        emulator = shutil.which(options.xemu)
        if not emulator:
            raise RuntimeError("xemu executable not found.")
        report["emulator_sha256"] = digest(Path(emulator))
        files = {}
        for key, filename in (("bootrom_path", "mcpx.bin"), ("flashrom_path", "bios.bin"),
                              ("hdd_path", "hdd.qcow2"), ("eeprom_path", "eeprom.bin")):
            path = (options.firmware / filename).resolve(strict=True)
            if not path.is_file():
                raise ValueError("Required local firmware file missing: " + filename)
            files[key] = path
        with tempfile.TemporaryDirectory(prefix="redux-xemu-") as temp:
            temp = Path(temp)
            shots = temp / "shots"
            shots.mkdir()
            # HDD writes use xemu's snapshot mode. EEPROM is always a disposable copy.
            eeprom = temp / "eeprom.bin"
            shutil.copyfile(files["eeprom_path"], eeprom)
            files["eeprom_path"] = eeprom
            files["dvd_path"] = iso
            config = temp / "xemu.toml"
            config.write_text(config_text(files, shots, options.ram, options.renderer), encoding="utf-8")
            env = dict(os.environ, XDG_CONFIG_HOME=str(temp / "config"),
                       XDG_DATA_HOME=str(temp / "data"), XDG_CACHE_HOME=str(temp / "cache"),
                       SDL_VIDEODRIVER="x11", SDL_VIDEO_DRIVER="x11")
            with (out / "xemu.log").open("wb") as log:
                process = subprocess.Popen([emulator, "-config_path", str(config),
                                            "-dvd_path", str(iso), "-snapshot"],
                                           stdout=log, stderr=subprocess.STDOUT, env=env)
                try:
                    wait_window(process)
                    for checkpoint in plan:
                        for key in checkpoint["keys"]:
                            command("xdotool", "key", "--delay", "150", key)
                        wait_live(process, checkpoint["wait"])
                        frame = screenshot(process, shots, out / (checkpoint["name"] + ".png"))
                        frame["checkpoint"] = checkpoint["name"]
                        report["frames"].append(frame)
                    report["status"] = summarize(report["frames"])
                    if options.baseline and report["status"] == "visual_evidence_collected":
                        baseline = json.loads(options.baseline.read_text(encoding="utf-8"))
                        report["baseline_comparison"] = compare_baseline(report, baseline)
                finally:
                    if process.poll() is None:
                        process.terminate()
                        try:
                            process.wait(timeout=10)
                        except subprocess.TimeoutExpired:
                            process.kill()
                            process.wait()
    except (OSError, ValueError, RuntimeError, ImportError, subprocess.SubprocessError) as error:
        report["status"] = "capture_failed"
        # Paths in local diagnostics stay in the local/authorized evidence archive.
        report["error"] = str(error)
    finally:
        (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(report["status"])
    return 0 if report["status"] == "visual_evidence_collected" else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, required=True)
    parser.add_argument("--firmware", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--plan", type=Path)
    parser.add_argument("--baseline", type=Path, help="Reviewed evidence report for exact checkpoint comparison")
    parser.add_argument("--ram", type=int, choices=[64, 128], default=64)
    parser.add_argument("--renderer", choices=["OPENGL", "VULKAN"], default="OPENGL")
    parser.add_argument("--xemu", default="xemu")
    parser.add_argument("--revision", default="unspecified")
    options = parser.parse_args()
    if sys.platform != "linux":
        parser.error("This private virtual-display runner requires Linux.")
    if os.environ.get("REDUX_XEMU_PRIVATE_DISPLAY") != "1":
        if not shutil.which("xvfb-run"):
            parser.error("Install Xvfb (xvfb-run) before running.")
        env = dict(os.environ, REDUX_XEMU_PRIVATE_DISPLAY="1")
        # Force a private X server even on a desktop; never send keys to the user.
        return subprocess.call(["xvfb-run", "-a", "-s", "-screen 0 1600x1200x24",
                                sys.executable, str(Path(__file__).resolve()), *sys.argv[1:]], env=env)
    return run(options)


if __name__ == "__main__":
    sys.exit(main())
