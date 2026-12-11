"""Open and play the editable orbit Blueprint on the real X11 renderer.
Screenshots are native window captures, not reconstructed images.
"""
import json
import math
import os
import pathlib
import signal
import struct
import subprocess
import sys
import time
import zlib
from Xlib import X, display

binary = pathlib.Path(sys.argv[1]).resolve()
root = pathlib.Path(sys.argv[2]).resolve()
own = root / "own"
own.mkdir(parents=True)
# The legacy authoring sequence explicitly selects list navigation; default groups are tested in compact desktop.
(own / 'blueprint-editor-layout.json').write_text(json.dumps({'version':1,'graphCategories':False}))
os.environ['NX_BLUEPRINT_TEST_GEOMETRY']='1'
os.environ['NX_BLUEPRINT_TEST_PREVIEW_CLOCK']='1'
fixture = pathlib.Path(__file__).parent / "examples" / (sys.argv[3] if len(sys.argv) > 3 else "camera-orbit.bp.json")
project = json.loads(fixture.read_text(encoding="utf-8"))
author = "--author" in sys.argv
record = "--record" in sys.argv
timed = fixture.name == "camera-orbit-timed.bp.json"
operations = {"insert": 0, "wire": 0, "value": 0, "graph_switch": 0}
if timed and author:
    project["graphs"][0]["nodes"][2]["values"]["place"] = "0,0.5,0"
    project["graphs"][0]["nodes"][2]["values"]["color"] = "0.92,0.35,0.12,1"
recovery = own / "blueprint-recovery.bp.json"
if not author:
    recovery.write_text(json.dumps(project), encoding="utf-8")
conn = display.Display()
log = root / "orbit.log"

def xdo(*args):
    return subprocess.check_output(["xdotool", *map(str, args)], text=True, stderr=subprocess.DEVNULL, timeout=10).strip()

def wait_for(predicate, label, process, timeout=30):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"App exited while waiting for {label}: {process.returncode}")
        if predicate():
            return
        time.sleep(0.1)
    raise RuntimeError(f"Timed out: {label}")

def move(x, y):
    geo = conn.create_resource_object("window", window).get_geometry()
    scale = min(geo.width / 1280, geo.height / 720)
    px = round(x * scale + (geo.width - 1280 * scale) / 2)
    py = round(y * scale + (geo.height - 720 * scale) / 2)
    xdo("mousemove", "--window", window, px, py)

def key(name):
    # Redux samples action keys per frame: a synthetic down/up pair in one
    # frame may be missed. Match the already proven desktop harness.
    xdo("keydown", name)
    try:
        time.sleep(0.20)
    finally:
        xdo("keyup", name)
    time.sleep(0.35)

def click(x, y):
    move(x, y)
    time.sleep(0.12)
    xdo("mousedown", 1)
    time.sleep(0.15)
    xdo("mouseup", 1)
    time.sleep(0.2)

def geometry():
    lines = [line.split("BP_GEOMETRY ", 1)[1] for line in log.read_text(errors="replace").splitlines() if "BP_GEOMETRY " in line]
    if not lines:
        return None, {}
    fields = lines[-1].split()
    return int(fields[0]), {int(field.split(":", 1)[0]): tuple(map(float, field.split(":", 1)[1].split(","))) for field in fields[1:]}

def right_add(x, y, query):
    graph, before = geometry()
    assert graph is not None and before, "No active rendered graph"
    index = len(before)
    operations["insert"] += 1
    move(x, y)
    time.sleep(0.12)
    xdo("mousedown", 3)
    time.sleep(0.15)
    xdo("mouseup", 3)
    time.sleep(0.2)
    xdo("type", "--delay", 35, query)
    time.sleep(0.2)
    key("Return")
    def added():
        active, nodes = geometry()
        if active != graph or len(nodes) != index + 1 or index not in nodes:
            return False
        try:
            actual = json.loads(recovery.read_text(encoding="utf-8"))["graphs"][graph]["nodes"]
            return len(actual) == index + 1 and actual[index]["kind"] == query
        except (OSError, ValueError, KeyError, IndexError):
            return False
    wait_for(added, f"insert {query} on graph {graph} at ({x}, {y})", process, timeout=8)

def value(x, y, text):
    operations["value"] += 1
    click(x, y)
    xdo("type", "--delay", 35, text)
    key("Return")
    time.sleep(0.3)

def components(x, y, values):
    operations["value"] += 1
    click(x, y)
    for i, text in enumerate(values):
        click(int(360 + 560 / len(values) * (i + 0.5)), 317)
        xdo("type", "--delay", 35, text)
    key("Return")
    time.sleep(0.3)

def wire(x1, y1, x2, y2):
    operations["wire"] += 1
    move(x1, y1)
    time.sleep(0.12)
    xdo("mousedown", 1)
    time.sleep(0.16)
    move(x2, y2)
    time.sleep(0.18)
    xdo("mouseup", 1)
    time.sleep(0.28)

def select_graph(graph):
    # Flat navigation begins below the Components section at logical y=230.
    click(100, 245 + 31 * graph)
    wait_for(lambda: geometry()[0] == graph, f"active graph {graph}", process, timeout=8)

def pin(graph, node, row, output=False):
    active, nodes = geometry()
    if active != graph or node not in nodes:
        raise RuntimeError(f"No current rendered pin geometry for graph {graph}, node {node}; active graph {active}")
    x, y, width, zoom = nodes[node]
    return round(x + (width if output else 0)), round(y + (38 + 22 * row) * zoom)

def connect(graph, src, out, dst, inp):
    expected = project["graphs"][graph]
    source_id = expected["nodes"][src]["id"]
    target_id = expected["nodes"][dst]["id"]
    matching = [link for link in expected["links"] if link["from"] == source_id and link["to"] == target_id]
    assert len(matching) == 1, matching
    expected_link = matching[0]
    start, end = pin(graph,src,out,True), pin(graph,dst,inp)
    label = f'graph {graph}: {source_id}.{expected_link["output"]} -> {target_id}.{expected_link["input"]}'
    print(f'Connecting {label} at {start} -> {end}', flush=True)
    wire(*start,*end)

    def has_wire():
        try:
            actual = json.loads(recovery.read_text(encoding="utf-8"))["graphs"][graph]
            source = actual["nodes"][src]["id"]
            target = actual["nodes"][dst]["id"]
            return any(link["from"] == source and link["to"] == target and
                       link["output"] == expected_link["output"] and link["input"] == expected_link["input"]
                       for link in actual["links"])
        except (OSError, ValueError, KeyError, IndexError):
            return False

    try:
        wait_for(has_wire, label, process, timeout=8)
    except RuntimeError:
        print("Recovery at failed connection:", recovery.read_text(encoding="utf-8"), flush=True)
        raise

def assert_authored(process, graph_index, nodes, links):
    def has_graph():
        try:
            graph = json.loads(recovery.read_text(encoding="utf-8"))["graphs"][graph_index]
            return len(graph["nodes"]) == nodes and len(graph["links"]) == links
        except (OSError, ValueError, KeyError, IndexError):
            return False
    wait_for(has_graph, f"graph {graph_index}: {nodes} nodes, {links} wires", process)
    actual = json.loads(recovery.read_text(encoding="utf-8"))["graphs"][graph_index]
    expected = project["graphs"][graph_index]
    def signature(g):
        kinds = {n["id"]: n["kind"] for n in g["nodes"]}
        return (sorted(kinds.values()), sorted((kinds[w["from"]], w["output"], kinds[w["to"]], w["input"]) for w in g["links"]))
    assert signature(actual) == signature(expected), (actual, expected)
    # Explicit scalar settings must survive checkpoint. Other values are node defaults.
    for n in actual["nodes"]:
        ref = next(e for e in expected["nodes"] if e["kind"] == n["kind"])
        for key, val in n.get("values", {}).items():
            assert ref.get("values", {}).get(key) == val, (key, val, ref)
    required = {"spawn:box": {"name": "Cube"}, "time:timeline": {"duration": "8"},
                "make:Vec3": {"x": "0", "y": "0.5", "z": "0"},
                "camera:orbit-timed": {"name": "Cube", "duration": "8"}}
    if timed and graph_index == 0:
        required["spawn:box"].update({"place": "0,0.5,0", "color": "0.92,0.35,0.12,1"})
    for n in actual["nodes"]:
        if n["kind"] in required:
            assert all(n.get("values", {}).get(k) == v for k, v in required[n["kind"]].items()), n

def author_scene(process):
    # Blank native document; every node is inserted via the right-click palette,
    # every value is entered through its actual input pin and every wire is dragged.
    right_add(500, 100, "spawn:plane")
    right_add(760, 325, "spawn:box")
    value(*pin(0,2,1), "Cube")
    if timed:
        components(*pin(0,2,2), ["0", "0.5", "0"])
        components(*pin(0,2,4), ["0.92", "0.35", "0.12", "1"])
    connect(0,0,0,1,0)
    connect(0,1,0,2,0)
    assert_authored(process, 0, 3, 2)
    capture("01-on-enter")
    if timed:
        # Edit actual native XYZ/RGBA inspector cells as one transaction.
        # Undo must restore the exact recovery document, including defaults.
        before = recovery.read_bytes()
        _, nodes = geometry()
        bx, by, bw, bz = nodes[2]
        click(round(bx + bw * 0.5), round(by + 12 * bz))
        opened = log.read_text(errors="replace").count("Edit Node opened")
        click(1145, 610)
        wait_for(lambda: log.read_text(errors="replace").count("Edit Node opened") > opened,
                 "typed box inspector", process)
        click(505, 304)
        xdo("type", "--delay", 35, "2")
        key("Tab")
        xdo("type", "--delay", 35, "3")
        key("Tab")
        xdo("type", "--delay", 35, "4")
        click(485, 392)
        for i, part in enumerate(("0.2", "0.4", "0.6", "0.8")):
            if i:
                key("Tab")
            xdo("type", "--delay", 35, part)
        capture("01-typed-inspector")
        assert recovery.read_bytes() == before
        click(915, 621)
        def typed_box_saved():
            values = json.loads(recovery.read_text(encoding="utf-8"))["graphs"][0]["nodes"][2]["values"]
            return values.get("place") == "2,3,4" and values.get("color") == "0.2,0.4,0.6,0.8"
        wait_for(typed_box_saved, "apply vector and colour together", process)
        key("ctrl+z")
        wait_for(lambda: recovery.read_bytes() == before, "one-step typed inspector undo", process)
        # A symmetric native bezier passes through the midpoint of its
        # endpoints. Use the actual rendered pin positions, not fixture XY.
        start, end = pin(0,1,0,True), pin(0,2,0)
        wx, wy = round((start[0]+end[0])/2), round((start[1]+end[1])/2)
        def insertion_menu():
            move(wx, wy)
            time.sleep(0.15)
            xdo("mousedown", 3)
            time.sleep(0.18)
            xdo("mouseup", 3)
            time.sleep(0.25)
            xdo("type", "--delay", 35, "spawn:plane")
        insertion_menu()
        capture("01-insert-on-wire")
        key("Escape")
        assert recovery.read_bytes() == before
        insertion_menu()
        key("Return")
        def inserted_between():
            graph = json.loads(recovery.read_text(encoding="utf-8"))["graphs"][0]
            nodes, links = graph["nodes"], graph["links"]
            if len(nodes)!=4 or len(links)!=3 or nodes[3]["kind"]!="spawn:plane":
                return False
            floor, box, inserted = nodes[1]["id"], nodes[2]["id"], nodes[3]["id"]
            edges = {(link["from"], link["to"]) for link in links}
            return (floor, inserted) in edges and (inserted, box) in edges and (floor, box) not in edges
        wait_for(inserted_between, "insert node into existing execution wire", process)
        key("ctrl+z")
        wait_for(lambda: recovery.read_bytes() == before, "one-step wire insertion undo", process)
    operations["graph_switch"] += 1
    select_graph(1)
    if timed:
        right_add(500, 100, "camera:orbit-timed")
        operations["value"] += 1
        click(*pin(1,1,1))
        click(500, 485)  # Cube sorts before Floor in the known-target list.
        key("Return")
        time.sleep(0.3)
        value(*pin(1,1,4), "8")
        connect(1,0,0,1,0)
        assert_authored(process, 1, 2, 1)
        capture("02-update")
        # Inspect the actual selected node, verify that opening and closing
        # the inspector leaves the checkpoint unchanged, and retain evidence.
        before = recovery.read_bytes()
        click(580, 112)
        click(1145, 610)
        wait_for(lambda: "Edit Node opened" in log.read_text(errors="replace"), "node inspector opened", process)
        capture("02-input-inspector")
        # Loop is the ninth visible row. Its typed dropdown opens upward.
        click(665, 528)
        capture("02-bool-choices")
        click(665, 476)  # True
        click(1055, 621)  # Cancel staged choice.
        assert recovery.read_bytes() == before
        click(1145, 610)
        click(665, 528)
        click(665, 476)
        click(915, 621)
        def loop_saved():
            return json.loads(recovery.read_text(encoding="utf-8"))["graphs"][1]["nodes"][1]["values"].get("loop") == "true"
        wait_for(loop_saved, "apply boolean choice", process)
        key("ctrl+z")
        wait_for(lambda: recovery.read_bytes() == before, "one-step boolean undo", process)
        operations["graph_switch"] += 1
        select_graph(2)
        right_add(500, 100, "render:space")
        connect(2,0,0,1,0)
        assert_authored(process, 2, 2, 1)
        capture("03-draw")
    else:
        right_add(500, 100, "time:timeline")
        right_add(272, 330, "make:Vec3")
        # Use the rendered widths to leave room between pins and avoid
        # opening a node context menu when inserting the next node.
        _, nodes = geometry()
        right_add(round(nodes[2][0] + nodes[2][2] + 44), 330, "math:orbit-position")
        _, nodes = geometry()
        camera_x = round(max(nodes[i][0] + nodes[i][2] for i in (1, 3)) + 36)
        assert camera_x < 1000, f"Camera input would leave the graph canvas: {camera_x}"
        right_add(camera_x, 115, "api:Space:Space::camera:Vec3,Vec3,float")
        value(*pin(1,1,2), "8")
        value(*pin(1,2,0), "0")
        value(*pin(1,2,1), "0.5")
        value(*pin(1,2,2), "0")
        connect(1,0,0,1,0)
        connect(1,1,0,4,0)
        connect(1,1,1,3,3)
        connect(1,2,0,3,0)
        connect(1,2,0,4,2)
        connect(1,3,0,4,1)
        assert_authored(process, 1, 5, 6)
        capture("02-update")
        # Follow a connected data input via its pin menu. This is navigation,
        # not graph authoring, and Back must restore the original camera.
        before = recovery.read_bytes()
        original = geometry()
        px, py = pin(1,4,1)
        move(px, py)
        time.sleep(0.15)
        xdo("mousedown",3)
        time.sleep(0.18)
        xdo("mouseup",3)
        time.sleep(0.25)
        click(min(px,1020)+110,min(py,540)+165)
        wait_for(lambda:"followed input" in log.read_text(errors="replace"),"follow connected source",process)
        wait_for(lambda:geometry()!=original,"source node framed",process)
        capture("02-source-navigation")
        click(795,18)
        wait_for(lambda:geometry()==original,"restore graph view with Back",process)
        assert recovery.read_bytes()==before
        operations["graph_switch"] += 1
        select_graph(2)
        right_add(272, 250, "event:canvas")
        right_add(500, 100, "api:Space:Space::draw:Canvas@")
        connect(2,0,0,2,0)
        connect(2,1,0,2,1)
        assert_authored(process, 2, 3, 2)
        capture("03-draw")
    # Retain the actual GUI-authored editable project, before launch.
    (root / "gui-authored-camera-orbit.bp.json").write_bytes(recovery.read_bytes())
    click(675, 53)
    wait_for(lambda: bool(list(own.glob("bp-*/Screen/main.as"))), "native export", process)
    exported = sorted(own.glob("bp-*/Screen/main.as"))[-1].read_text(encoding="utf-8")
    assert "SolidBox" in exported and "SolidPlane" in exported and "Space::camera" in exported
    (root / "gui-authored-main.as").write_text(exported, encoding="utf-8")
    expected = {"insert": 4 if timed else 8, "wire": 4 if timed else 10, "value": 5, "graph_switch": 2}
    assert operations == expected, (operations, expected)
    (root / "authoring-operations.json").write_text(json.dumps(operations, indent=2), encoding="utf-8")
    print(f"GUI-authored camera orbit: {operations}, exported native source.", flush=True)

frame_metrics = {}

def capture(label):
    win = conn.create_resource_object("window", window)
    geo = win.get_geometry()
    image = win.get_image(0, 0, geo.width, geo.height, X.ZPixmap, 0xffffffff)
    data = image.data
    # Xvfb is configured for depth 24, stored as little-endian BGRX.
    assert len(data) == geo.width * geo.height * 4
    scanlines = []
    for y in range(geo.height):
        row = data[y * geo.width * 4:(y + 1) * geo.width * 4]
        rgb = bytearray(geo.width * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = row[2::4], row[1::4], row[0::4]
        scanlines.append(b"\x00" + rgb)
    def chunk(kind, payload):
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", geo.width, geo.height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(scanlines))) + chunk(b"IEND", b"")
    (root / (label + ".png")).write_bytes(png)
    if label[0] == "0" and label[1] in "456789":
        orange = 0
        for yy in range(geo.height // 3, geo.height * 2 // 3):
            for xx in range(geo.width // 3, geo.width * 2 // 3):
                b, g, r = data[(yy * geo.width + xx) * 4:(yy * geo.width + xx) * 4 + 3]
                if r > 70 and r > g * 1.3 and g > b * 1.25:
                    orange += 1
        print(f"{label}: central orange pixels={orange}", flush=True)
        frame_metrics[label] = {"central_orange_pixels": orange, "width": geo.width, "height": geo.height,
                                "crc32": f"{zlib.crc32(data):08x}"}
        (root / "frame-metrics.json").write_text(json.dumps(frame_metrics, indent=2), encoding="utf-8")

with log.open("wb") as out:
    recorder = None
    recorder_log = None
    process = subprocess.Popen([str(binary), "--blueprint-studio", "--silent", "--size", "1280", "720", "--saves", str(root)], stdout=out, stderr=subprocess.STDOUT)
    try:
        window = None
        def find_window():
            global window
            try:
                window = int(xdo("search", "--onlyvisible", "--name", "^Nexgen Blueprint Studio$").splitlines()[0])
                return True
            except (subprocess.CalledProcessError, IndexError, ValueError):
                return False
        wait_for(find_window, "visible window", process)
        xdo("windowfocus", "--sync", window)
        wait_for(lambda: "workspace ready" in log.read_text(errors="replace"), "studio", process)
        time.sleep(0.6)
        if author:
            author_scene(process)
        else:
            capture("01-on-enter")
            select_graph(1)
            capture("02-update")
            select_graph(2)
            capture("03-draw")
        if record:
            recorder_log = (root / "recording.log").open("wb")
            recorder = subprocess.Popen(["ffmpeg", "-hide_banner", "-loglevel", "warning", "-y",
                "-f", "x11grab", "-framerate", "15", "-window_id", str(window), "-i", os.environ["DISPLAY"],
                "-an", "-t", "120", "-c:v", "libx264", "-threads", "2", "-preset", "ultrafast", "-crf", "23",
                "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(root / "native-preview.mp4")],
                stdin=subprocess.PIPE, stdout=recorder_log, stderr=subprocess.STDOUT)
            time.sleep(0.4)
            if recorder.poll() is not None:
                raise RuntimeError("Native recording could not start")
        click(553, 53)
        wait_for(lambda: "preview started: Screen" in log.read_text(errors="replace"), "orbit preview", process)
        def clock():
            rows = [line.split("BP_PREVIEW_CLOCK ", 1)[1] for line in log.read_text(errors="replace").splitlines()
                    if "BP_PREVIEW_CLOCK " in line]
            return tuple(map(float, rows[-1].split())) if rows else None

        for seconds, label in [(0.25,"04-start"),(2,"05-quarter"),(4,"06-half"),(6,"07-three-quarters"),(9,"08-return"),(10,"09-hold")]:
            wait_for(lambda: clock() is not None and clock()[0] >= seconds,
                     f"preview simulation {seconds}s", process, timeout=60)
            sample = clock()
            time.sleep(0.15)
            assert process.poll() is None
            capture(label)
            frame_metrics[label]["simulation_seconds"] = sample[0]
            frame_metrics[label]["camera"] = list(sample[1:])
            (root / "frame-metrics.json").write_text(json.dumps(frame_metrics, indent=2), encoding="utf-8")
        if recorder is not None:
            if recorder.poll() is None:
                recorder.stdin.write(b"q")
                recorder.stdin.flush()
            assert recorder.wait(timeout=20) == 0, "Native recording failed"
            assert (root / "native-preview.mp4").stat().st_size > 10000
            print("Retained native preview recording.", flush=True)
        key("Escape")
        wait_for(lambda: "preview stopped" in log.read_text(errors="replace"), "preview stop", process)
        assert "Preview error:" not in log.read_text(errors="replace")
        bad_frames = [label for label, info in frame_metrics.items() if label != "04-start" and info["central_orange_pixels"] < 100]
        assert not bad_frames, f"Cube not visible in central third: {bad_frames}"
        returned, held = frame_metrics["08-return"], frame_metrics["09-hold"]
        for frame in (returned, held):
            assert math.dist(frame["camera"], [0, 2.5, 6]) < 0.002, f"Camera did not return to endpoint: {frame}"
        assert math.dist(returned["camera"], held["camera"]) < 0.0001, "Endpoint camera moved"
        # Allow only tiny raster variation after proving the exact camera endpoint.
        assert abs(returned["central_orange_pixels"] - held["central_orange_pixels"]) <= max(12, returned["central_orange_pixels"] * 0.005), "Endpoint image changed"
        assert math.dist(frame_metrics["05-quarter"]["camera"], frame_metrics["06-half"]["camera"]) > 2, "Camera did not orbit"
        assert frame_metrics["05-quarter"]["crc32"] != frame_metrics["06-half"]["crc32"], "No rendered motion detected"
        print("Native orbit Blueprint loaded, rendered and captured at six times.")
    except Exception:
        # Preserve the final UI state even when a graph assertion or preview transition fails.
        if window is not None and process.poll() is None:
            try:
                capture("failure-state")
            except Exception as capture_error:
                print(f"Could not capture failure state: {capture_error}", flush=True)
        raise
    finally:
        if recorder is not None and recorder.poll() is None:
            recorder.send_signal(signal.SIGINT)
            try:
                recorder.wait(timeout=10)
            except subprocess.TimeoutExpired:
                recorder.kill()
                recorder.wait()
        if recorder_log is not None:
            recorder_log.close()
        process.terminate()
        process.wait(timeout=10)
        conn.close()
        print(log.read_text(errors="replace"))
