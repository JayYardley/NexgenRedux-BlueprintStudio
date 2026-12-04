#!/usr/bin/env python3
"""Inventory an operator-captured xemu guest RenderDoc frame, offline.

Run with Python matching the installed RenderDoc bindings. A host/UI capture
without NV097 markers is retained as a diagnostic, not accepted as guest evidence.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys

from xemu_evidence import digest


def inventory(controller):
    structured = controller.GetStructuredFile()
    stack = list(controller.GetRootActions())
    marker_count = 0
    action_count = 0
    examples = []
    while stack:
        action = stack.pop()
        action_count += 1
        if action_count > 1000000:
            raise ValueError("Capture exceeds action inventory budget.")
        name = action.GetName(structured)
        if "NV097" in name:
            marker_count += 1
            if len(examples) < 16:
                examples.append({"event": int(action.eventId), "name": name[:200]})
        stack.extend(action.children)
    textures = []
    for tex in controller.GetTextures():
        if len(textures) >= 16384:
            raise ValueError("Capture exceeds texture inventory budget.")
        usage = Counter(str(item.usage) for item in controller.GetUsage(tex.resourceId))
        textures.append({
            "resource_id": str(tex.resourceId),
            "width": int(tex.width), "height": int(tex.height), "depth": int(tex.depth),
            "array_size": int(tex.arraysize), "mips": int(tex.mips),
            "format": tex.format.Name(),
            "creation_flags": str(tex.creationFlags),
            "usage_counts": dict(sorted(usage.items())),
        })
    return {"action_count": action_count, "nv097_marker_count": marker_count,
            "marker_examples": examples, "guest_marker_present": marker_count > 0,
            "textures": textures, "guest_boot_verified": False,
            "hardware_verified": False}


def succeeded(result, rd):
    return getattr(result, "code", result) == rd.ResultCode.Succeeded


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    options = parser.parse_args()
    report = {"schema": "redux-xemu-renderdoc-inventory-v1", "status": "inventory_failed",
              "guest_boot_verified": False, "hardware_verified": False}
    cap = controller = None
    try:
        import renderdoc as rd
        capture = options.capture.resolve(strict=True)
        if not capture.is_file() or capture.suffix.lower() != ".rdc":
            raise ValueError("Expected a local .rdc capture file.")
        report["capture_sha256"] = digest(capture)
        cap = rd.OpenCaptureFile()
        result = cap.OpenFile(str(capture), "", None)
        if not succeeded(result, rd):
            raise RuntimeError("RenderDoc could not open capture: " + str(result))
        result, controller = cap.OpenCapture(rd.ReplayOptions(), None)
        if not succeeded(result, rd) or controller is None:
            raise RuntimeError("RenderDoc could not replay capture: " + str(result))
        report.update(inventory(controller))
        report["status"] = ("guest_marker_inventory_collected" if report["guest_marker_present"]
                            else "host_or_unmarked_capture_review")
    except (ImportError, OSError, RuntimeError, ValueError, AttributeError, TypeError) as error:
        report["error"] = str(error)
    finally:
        if controller is not None:
            controller.Shutdown()
        if cap is not None:
            cap.Shutdown()
    with options.output.open("x", encoding="utf-8") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    return 0 if report["status"] == "guest_marker_inventory_collected" else 1


if __name__ == "__main__":
    sys.exit(main())
