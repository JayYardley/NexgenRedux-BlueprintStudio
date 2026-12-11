"""Native X11 project-library and first-person starter regression."""
import json
import os
import pathlib
import struct
import subprocess
import sys
import time
import zlib
from Xlib import X, display

binary = pathlib.Path(sys.argv[1]).resolve()
root = pathlib.Path(sys.argv[2]).resolve()
root.mkdir(parents=True)
own = root / "own"
log = root / "library.log"
conn = display.Display()
os.environ["NX_BLUEPRINT_TEST_INPUT_ACK"] = "1"

def xdo(*args):
    return subprocess.check_output(["xdotool", *map(str,args)], text=True, stderr=subprocess.DEVNULL, timeout=10).strip()

def wait_for(predicate, label, timeout=45):
    until = time.monotonic()+timeout
    while time.monotonic()<until:
        if process.poll() is not None:
            raise RuntimeError(f"Redux exited during {label}: {process.returncode}")
        if predicate():
            return
        time.sleep(0.1)
    raise RuntimeError(f"Timed out: {label}")

def find_window():
    global window
    try:
        window = int(xdo("search","--onlyvisible","--name","^Nexgen( Redux)?$").splitlines()[0])
        return True
    except (subprocess.CalledProcessError, IndexError, ValueError):
        return False

def logged(message):
    return message in log.read_text(errors="replace")

def click(x,y):
    xdo("mousemove","--window",window,x,y)
    time.sleep(0.15)
    xdo("mousedown",1)
    try:
        # Software-rendered editor frames may exceed the old 200 ms pulse.
        time.sleep(0.45)
    finally:
        xdo("mouseup",1)
    time.sleep(0.45)

def confirmed_click(x,y,predicate,label):
    # The native editor samples button state per update. Hold the press until
    # its own observable state acknowledges it, rather than replaying a click
    # that might already have toggled a control. Always release on failure.
    xdo("mousemove","--window",window,x,y)
    time.sleep(0.15)
    xdo("mousedown",1)
    try:
        wait_for(predicate,label)
    finally:
        xdo("mouseup",1)
    time.sleep(0.5)

def region_pixels(x,y,width,height):
    conn.sync()
    win=conn.create_resource_object("window",window)
    image=win.get_image(x,y,width,height,X.ZPixmap,0xffffffff)
    return image.data

def select_outliner_mode(event,label):
    count=log.read_text(errors="replace").count(event)
    before=region_pixels(965,78,230,26)
    confirmed_click(1235,90,lambda:log.read_text(errors="replace").count(event)>count,label)
    wait_for(lambda:region_pixels(965,78,230,26)!=before,"present "+label)

def drag(x1,y1,x2,y2):
    xdo("mousemove","--window",window,x1,y1)
    time.sleep(0.15)
    xdo("mousedown",1)
    try:
        time.sleep(0.2)
        xdo("mousemove","--window",window,x2,y2)
        time.sleep(0.5)
    finally:
        xdo("mouseup",1)
    time.sleep(0.5)

def key(name, duration=0.2):
    xdo("keydown",name)
    try:
        time.sleep(duration)
    finally:
        xdo("keyup",name)
    time.sleep(0.35)

def capture(name):
    win=conn.create_resource_object("window",window)
    geo=win.get_geometry()
    image=win.get_image(0,0,geo.width,geo.height,X.ZPixmap,0xffffffff)
    data=image.data
    assert len(data)==geo.width*geo.height*4
    scanlines=[]
    for yy in range(geo.height):
        row=data[yy*geo.width*4:(yy+1)*geo.width*4]
        rgb=bytearray(geo.width*3)
        rgb[0::3],rgb[1::3],rgb[2::3]=row[2::4],row[1::4],row[0::4]
        scanlines.append(b"\x00"+rgb)
    def chunk(kind,payload):
        return struct.pack(">I",len(payload))+kind+payload+struct.pack(">I",zlib.crc32(kind+payload)&0xffffffff)
    png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",geo.width,geo.height,8,2,0,0,0))
    png+=chunk(b"IDAT",zlib.compress(b"".join(scanlines)))+chunk(b"IEND",b"")
    (root/(name+".png")).write_bytes(png)
    return zlib.crc32(data)

# Bare executable launch must open the library, without --blueprint-projects.
direct=root/"direct-start"
direct.mkdir()
direct_log=root/"direct-start.log"
with direct_log.open("wb") as out:
    process=subprocess.Popen([str(binary.with_name("nexgen-blueprint-studio")),"--silent","--size","1280","720","--saves",str(direct)],stdout=out,stderr=subprocess.STDOUT)
    try:
        def direct_window():
            global window
            try:
                window=int(xdo("search","--onlyvisible","--name","^Nexgen Blueprint Studio$").splitlines()[0])
                return True
            except (subprocess.CalledProcessError, IndexError, ValueError):
                return False
        wait_for(lambda:direct_window() and "project library opened" in direct_log.read_text(errors="replace"),"bare Studio project library")
        # The project-library log precedes the first presented GPU frame. Do not
        # send clicks while the window is still showing its blank startup surface.
        def library_presented():
            win=conn.create_resource_object("window",window)
            geo=win.get_geometry()
            if geo.width<280 or geo.height<340:
                return False
            a=win.get_image(100,180,1,1,X.ZPixmap,0xffffffff)
            b=win.get_image(270,180,1,1,X.ZPixmap,0xffffffff)
            return a is not None and b is not None and a.data!=b.data
        wait_for(library_presented,"first rendered project library frame")
        capture("00-direct-launch")
        # Separate host/save root so the editable reference draft cannot affect
        # the existing first-person project/recovery interaction regression.
        xdo("windowfocus","--sync",window)
        click(140,338)
        wait_for(lambda:"reference folder expanded" in direct_log.read_text(errors="replace"),"expand permanent reference folder")
        capture("00b-redux-reference-folder")
        click(126,418)
        xdo("type","--delay",35,"tiles")
        key("Return")
        capture("00c-reference-search")
        click(1205,180)  # Where a user project would have its delete control.
        wait_for(lambda:"opened Redux reference tiles" in direct_log.read_text(errors="replace"),"open permanent Tiles reference")
        direct_own=direct/"own"
        assert not list(direct_own.glob("blueprint-project-*.bp.json")), "Reference was installed as a deletable user project"
        reference=list(direct_own.glob("bpa-*/Screen/asset/studio-reference/original.as"))
        assert reference and reference[0].stat().st_size>0
        click(77,18); click(77,48)
        click(140,338)
        capture("00d-reference-reopened")
        click(1120,133)
        process.wait(timeout=10)
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=10)

with log.open("wb") as out:
    process=subprocess.Popen([str(binary),"--silent","--size","1280","720","--saves",str(root)],stdout=out,stderr=subprocess.STDOUT)
    window=None
    try:
        wait_for(find_window,"normal Redux library")
        xdo("windowfocus","--sync",window)
        wait_for(lambda:logged("AngelScript"),"engine initialization")
        time.sleep(2)
        capture("01-redux-library")
        # The pinned showcase now groups by category, with a 44px heading
        # above "This machine". The synthetic desktop tool remains first in
        # that group. Click its body, not the heading or a different demo.
        browser_window=window
        click(170,240)
        wait_for(lambda:logged("showcase project launcher requested"),"first machine-specific Studio tile click")
        def find_studio():
            global window
            try:
                window=int(xdo("search","--onlyvisible","--name","^Nexgen Blueprint Studio$").splitlines()[0])
                return window!=browser_window
            except (subprocess.CalledProcessError, IndexError, ValueError):
                return False
        wait_for(lambda:logged("project library opened") and find_studio(),"Blueprint Studio library tile")
        xdo("windowfocus","--sync",window)
        capture("02-project-browser")
        click(140,234)  # New project
        capture("03a-starter-thumbnails")
        click(740,215)  # First person template
        click(500,592)  # Project name: focusing it must preserve its contents.
        key("ctrl+a")
        xdo("type","--delay",50,"First Person Test")
        # Preserve the custom name while browsing other starters/categories.
        click(440,354)  # Third person
        click(870,181)  # Labs
        capture("03b-starter-labs")
        click(360,181)  # All starters
        click(740,252)  # First person again
        capture("03c-starter-ready")
        key("Return")
        path=own/"blueprint-project-First Person Test.bp.json"
        wait_for(lambda:path.is_file() and logged("Created First Person Test from first-person"),"compile and save named template")
        project=json.loads(path.read_text())
        # Beta 9 adds the weapon and magazine state functions to the starter.
        assert len(project["graphs"])==15
        assert {"UpdateWeapon", "UpdateWeaponState"} <= {g["name"] for g in project["graphs"]}
        assert all(g.get("comments") for g in project["graphs"])
        assert (own/project["assetRoot"]/"_global/model/robot.glb").stat().st_size>0
        capture("03-initial-graph")
        click(553,53)
        wait_for(lambda:logged("preview started: Screen"),"native first person preview")
        time.sleep(2)
        first=capture("04-first-person")
        key("w",1.0)
        second=capture("05-walk")
        assert first!=second,"Movement did not change the rendered view"
        key("space",0.15)
        capture("06-jump")
        key("Escape")
        wait_for(lambda:logged("preview stopped"),"return from play")
        assert not logged("Preview error:")
        click(675,53)
        wait_for(lambda:bool(list(own.glob("bp-*/Screen/main.as"))),"export native source")
        source=sorted(own.glob("bp-*/Screen/main.as"))[-1]
        assert "bp_player_motion" in source.read_text()
        assert (source.parent.parent/"_global/model/robot.glb").stat().st_size>0
        click(77,18); click(77,48)
        capture("07-reopen-project-library")
        click(500,180)
        wait_for(lambda:logged("Opened "+path.name),"reopen saved project")
        assert json.loads(path.read_text())==project
        # Integrated tabs must be reachable directly from the graph toolbar.
        actors=[a for a in project.get("visualAssets",[]) if a["kind"]=="actor"]
        assert len(actors)==49, "Polished arena must retain its original route and authored scenery"
        assert {"Arena floor", "Range target A", "Range target B", "Traversal platform"} <= {a["title"] for a in actors}
        initial_placed=len(actors)
        def placed_count():
            return sum(n["kind"]=="actor:spawn-asset" for g in json.loads(path.read_text())["graphs"] for n in g["nodes"])
        assert placed_count()==initial_placed
        click(373,53)
        wait_for(lambda:logged("Framed scene actors."),"integrated scene viewport")
        capture("08-integrated-scene")
        # Use a fresh event for each choice; old Perspective logs must not
        # satisfy a later transition. Wait for the menu itself to be presented
        # before selecting, since rebuilding a view can delay input frames.
        def view_menu_pixels():
            conn.sync()
            win=conn.create_resource_object("window",window)
            return win.get_image(250,110,50,22,X.ZPixmap,0xffffffff).data
        def select_view(y, event, label, opener=322):
            opened=log.read_text(errors="replace").count("scene viewport menu opened")
            previous=log.read_text(errors="replace").count(event)
            before=view_menu_pixels()
            confirmed_click(opener,90,lambda:log.read_text(errors="replace").count("scene viewport menu opened")>opened,"open viewport menu")
            wait_for(lambda:view_menu_pixels()!=before,"present viewport menu")
            confirmed_click(270,y,lambda:log.read_text(errors="replace").count(event)>previous,label)
        # Top view reconstruction can block several software-rendered frames.
        # Wait for the view transition and for the actual palette press to be
        # consumed before moving the pointer. Never replay a successful drop.
        view_before=region_pixels(230,78,82,26)
        # Clicking the label now opens the same combo as the arrow.
        select_view(150,"scene viewport Top","switch to Top before placement",opener=270)
        wait_for(lambda:region_pixels(230,78,82,26)!=view_before,"present Top viewport button")
        start_count=log.read_text(errors="replace").count("scene palette drag started")
        commit_count=log.read_text(errors="replace").count("scene palette placement committed")
        xdo("mousemove","--window",window,100,135)
        time.sleep(0.15)
        xdo("mousedown",1)
        try:
            wait_for(lambda:log.read_text(errors="replace").count("scene palette drag started")>start_count,"native primitive palette drag begins")
            xdo("mousemove","--window",window,660,375)
            time.sleep(0.5)
        finally:
            xdo("mouseup",1)
        wait_for(lambda:log.read_text(errors="replace").count("scene palette placement committed")>commit_count,"native primitive drop committed")
        # Save only after the editor confirms the document mutation.
        xdo("keydown","ctrl+s")
        try:
            wait_for(lambda:placed_count()==initial_placed+1,"primitive placement saved from scene")
        finally:
            xdo("keyup","ctrl+s")
        time.sleep(0.5)
        # The new primitive is selected. Switch back to perspective and frame it.
        # The default 1280x720 viewport is [228,112]..[972,520];
        # a framed cube has its pivot at (600,316), Y arrow at (600,260).
        view_before=region_pixels(230,78,82,26)
        select_view(122,"scene viewport Perspective","restore perspective after placement")
        wait_for(lambda:region_pixels(230,78,82,26)!=view_before,"present Perspective viewport button")
        framed=log.read_text(errors="replace").count("Framed scene actors.")
        confirmed_click(385,90,lambda:log.read_text(errors="replace").count("Framed scene actors.")>framed,"frame new primitive")
        time.sleep(0.5)
        capture("08a-scene-move-gizmo")
        before_transform=json.loads(path.read_text())
        def placements(doc):
            return {n["id"]:n["values"] for g in doc["graphs"] for n in g["nodes"] if n["kind"]=="actor:spawn-asset"}
        initial_ids=set(placements(project))
        new_ids=set(placements(before_transform))-initial_ids
        assert len(new_ids)==1, f"Expected one new placed actor, got {new_ids}"
        placed_id=new_ids.pop()
        assert initial_ids <= set(placements(before_transform)), "Existing placements disappeared"
        new_assets={a["id"] for a in before_transform["visualAssets"] if a["kind"]=="actor"}-{a["id"] for a in actors}
        assert len(new_assets)==1, "Expected one new primitive asset"
        placed_asset=new_assets.pop()
        def placement_values():
            nodes=[n for g in json.loads(path.read_text())["graphs"] for n in g["nodes"] if n["kind"]=="actor:spawn-asset" and n["id"]==placed_id]
            assert len(nodes)==1, "Placed actor identity changed"
            return nodes[0]["values"]
        original_place=placement_values()["place"]
        body_count=log.read_text(errors="replace").count("scene actor selected without transform")
        xdo("mousemove","--window",window,600,316)
        xdo("mousedown",1)
        try:
            wait_for(lambda:log.read_text(errors="replace").count("scene actor selected without transform")>body_count,"native actor body selected without transform")
            xdo("mousemove","--window",window,680,360)
            time.sleep(0.5)
        finally:
            released=log.read_text(errors="replace").count("workspace mouse released")
            xdo("mouseup",1)
        wait_for(lambda:log.read_text(errors="replace").count("workspace mouse released")>released,"body drag release")
        key("ctrl+s")
        assert placements(json.loads(path.read_text()))==placements(before_transform),"Actor-body drag unexpectedly moved an actor"
        # A body hit may legitimately select a different overlapping arena actor.
        # Select the unique newly created asset through the actual Outliner UI.
        before_search=region_pixels(990,108,230,32)
        click(1100,124)
        xdo("type","--delay",50,placed_asset)
        key("Return")
        xdo("mousemove","--window",window,680,360)
        wait_for(lambda:region_pixels(990,108,230,32)!=before_search,"present filtered Outliner")
        marker="Outliner drag armed "+placed_id
        old=log.read_text(errors="replace").count(marker)
        confirmed_click(1100,157,lambda:log.read_text(errors="replace").count(marker)>old,"select exact new actor in filtered Outliner")
        # Restore the unfiltered list before subsequent organization tests.
        click(1100,124)
        xdo("key","--repeat",len(placed_asset),"--delay",70,"BackSpace")
        key("Return")
        xdo("mousemove","--window",window,680,360)
        wait_for(lambda:region_pixels(990,108,230,32)==before_search,"restore unfiltered Outliner")
        framed=log.read_text(errors="replace").count("Framed scene actors.")
        confirmed_click(385,90,lambda:log.read_text(errors="replace").count("Framed scene actors.")>framed,"frame the exact selected primitive")
        time.sleep(0.5)
        live_count=log.read_text(errors="replace").count("scene transform live preview mode 0")
        commit_marker="scene transform committed mode 0 actor "+placed_id
        arm_marker="scene transform armed actor "+placed_id
        transform_commit_count=log.read_text(errors="replace").count(commit_marker)
        arm_count=log.read_text(errors="replace").count(arm_marker)
        xdo("mousemove","--window",window,600,260)
        xdo("mousedown",1)
        try:
            wait_for(lambda:log.read_text(errors="replace").count(arm_marker)>arm_count,"arm gizmo on the exact newly placed actor")
            xdo("mousemove","--window",window,600,215)
            wait_for(lambda:log.read_text(errors="replace").count("scene transform live preview mode 0")>live_count,"real native scene actor transform while LMB is held")
            capture("08a-scene-transform-held")
            assert json.loads(path.read_text())==before_transform,"Drag wrote the saved document before release"
        finally:
            xdo("mouseup",1)
        # A release can trigger an expensive synchronous preview rebuild.
        # A fixed 200 ms Ctrl+S pulse may occur entirely inside that frame.
        # First require a real document mutation, then hold Save until the
        # changed placement is observed on disk (not merely in the preview).
        wait_for(lambda:log.read_text(errors="replace").count(commit_marker)>transform_commit_count,
                 "commit released scene transform")
        # Re-arm the shortcut after the synchronous preview rebuild.
        xdo("keyup","ctrl+s")
        deadline = time.monotonic()+45
        while placement_values()["place"]==original_place and time.monotonic()<deadline:
            if process.poll() is not None:
                raise RuntimeError(f"Redux exited during scene save: {process.returncode}")
            xdo("windowfocus","--sync",window)
            time.sleep(0.5)
            xdo("keydown","ctrl+s")
            try:
                time.sleep(0.75)
            finally:
                xdo("keyup","ctrl+s")
            time.sleep(0.75)
        assert placement_values()["place"]!=original_place, "Committed scene actor transform was not saved"
        time.sleep(0.5)
        # The actual visual rotation/scale geometry is captured for review.
        click(385,90)
        def cycle_gizmo(mode):
            marker = f"scene gizmo mode {mode}"
            before = log.read_text(errors="replace").count(marker)
            released = log.read_text(errors="replace").count("scene gizmo key released")
            xdo("keydown", "e")
            try:
                wait_for(lambda:log.read_text(errors="replace").count(marker)>before, f"E switches to mode {mode}")
            finally:
                xdo("keyup", "e")
            wait_for(lambda:log.read_text(errors="replace").count("scene gizmo key released")>released, "editor samples E release")
            assert log.read_text(errors="replace").count(marker)==before+1, "One press must cycle exactly once"
        cycle_gizmo(1)
        capture("08a-scene-rotation-rings")
        cycle_gizmo(2)
        capture("08a-scene-scale-handles")
        cycle_gizmo(0)
        # WASD changes the camera; Space frames the selected actor again.
        xdo("mousemove","--window",window,650,340)
        before_camera=capture("08a-camera-before-wasd")
        nav_count=log.read_text(errors="replace").count("scene keyboard navigation")
        key("w",0.45)
        wait_for(lambda:log.read_text(errors="replace").count("scene keyboard navigation")>nav_count,"WASD scene navigation")
        assert capture("08a-camera-after-wasd")!=before_camera
        wait_for(lambda:"scene keyboard stop Y " in log.read_text(errors="replace"),"flight stop")
        flight_lines=log.read_text(errors="replace").splitlines()
        start_y=float([line.split("scene keyboard navigation Y ")[-1] for line in flight_lines if "scene keyboard navigation Y " in line][-1])
        stop_y=float([line.split("scene keyboard stop Y ")[-1] for line in flight_lines if "scene keyboard stop Y " in line][-1])
        assert stop_y<start_y,"Forward flight did not follow downward camera pitch"
        # While flying, wheel changes speed rather than dolly distance.
        speed_count=log.read_text(errors="replace").count("scene flight speed ")
        xdo("keydown","w")
        try:
            time.sleep(0.2)
            xdo("click",4)
            wait_for(lambda:log.read_text(errors="replace").count("scene flight speed ")>speed_count,"wheel accelerates scene flight")
        finally:
            xdo("keyup","w")
        prefs=own/"blueprint-editor-layout.json"
        wait_for(lambda:prefs.is_file() and json.loads(prefs.read_text()).get("sceneFlightSpeed",0)>12,"persist flight speed")
        speed_before=json.loads(prefs.read_text())["sceneFlightSpeed"]
        xdo("mousedown",3)
        try:
            xdo("click",4)
            wait_for(lambda:json.loads(prefs.read_text())["sceneFlightSpeed"]>speed_before,"RMB wheel changes speed without WASD")
        finally:
            xdo("mouseup",3)
        click(112,18); click(112,188)
        def settings_window():
            try:
                return int(xdo("search","--onlyvisible","--name","^Editor Settings$").splitlines()[0])
            except (subprocess.CalledProcessError,IndexError,ValueError):
                return None
        wait_for(settings_window,"native modeless Editor Settings")
        settings=settings_window()
        def settings_click(x,y):
            xdo("mousemove","--window",settings,x,y)
            xdo("click",1)
            time.sleep(0.3)
        xdo("windowfocus","--sync",settings)
        # Select by the real native panel's searchable label, not by a row
        # index: new settings must not silently redirect the test's clicks.
        settings_query=""
        def select_setting(query):
            settings_click(60,54)
            if settings_query:
                xdo("key",*(["BackSpace"]*len(settings_query)))
            xdo("type","--delay",35,query)
            time.sleep(0.35)
            settings_click(60,86)  # first filtered row
            return query
        settings_query=select_setting("Appearance theme (activate")
        settings_click(60,540)
        wait_for(lambda:json.loads(prefs.read_text()).get("appearanceTheme")==1,"switch to Light theme in native Settings")
        capture("08a-editor-light-theme")
        settings_click(480,86)
        wait_for(lambda:json.loads(prefs.read_text()).get("appearanceTheme")==0,"reset theme independently to Dark")
        settings_query=select_setting("Editor sky")
        settings_click(60,540)
        wait_for(lambda:json.loads(prefs.read_text()).get("sceneSky") is False,"disable editor sky via floating Settings")
        settings_click(480,86)
        wait_for(lambda:json.loads(prefs.read_text()).get("sceneSky") is True,"reset sky without reopening Settings")
        settings_query=select_setting("Camera field of view")
        settings_click(100,505)
        xdo("key","BackSpace","BackSpace","BackSpace","BackSpace","BackSpace","BackSpace","BackSpace","BackSpace")
        xdo("type","65")
        settings_click(240,540)
        wait_for(lambda:json.loads(prefs.read_text()).get("sceneCameraFov")==65,"apply exact FOV in open Settings")
        settings_click(60,86)
        settings_click(445,505)
        wait_for(lambda:json.loads(prefs.read_text()).get("sceneCameraFov",0)>65,"live FOV slider applies without Apply")
        settings_click(480,86)
        wait_for(lambda:json.loads(prefs.read_text()).get("sceneCameraFov")==55,"reset only FOV to default")
        assert json.loads(prefs.read_text()).get("sceneSky") is True,"Resetting FOV changed sky"
        assert json.loads(prefs.read_text()).get("appearanceTheme")==0,"Resetting FOV changed theme"
        settings_click(440,540)
        xdo("windowfocus","--sync",window)
        capture("08a-scene-sky-enabled")
        frame_count=log.read_text(errors="replace").count("scene Space frame")
        key("space")
        wait_for(lambda:log.read_text(errors="replace").count("scene Space frame")>frame_count,"Space frames selected scene actor")
        capture("08a-scene-details")
        def edit_scene_inline(x,y,row,axis,value,label):
            ready=f"scene inline ready row {row} axis {axis} actor {placed_id}"
            previous=log.read_text(errors="replace").count(ready)
            confirmed_click(x,y,lambda:log.read_text(errors="replace").count(ready)>previous,"begin "+label)
            xdo("type","--delay",45,value)
            applied=f"scene inline applied row {row} axis {axis} actor {placed_id}"
            previous=log.read_text(errors="replace").count(applied)
            xdo("keydown","Return")
            try:
                wait_for(lambda:log.read_text(errors="replace").count(applied)>previous,"apply "+label)
            finally:
                xdo("keyup","Return")
            # Commit may rebuild the scene. Start Save only after the real
            # commit, and hold it until the existing save path acknowledges it.
            saved="saved project own/"+path.name
            previous=log.read_text(errors="replace").count(saved)
            xdo("keydown","ctrl+s")
            try:
                wait_for(lambda:log.read_text(errors="replace").count(saved)>previous,"save "+label)
            finally:
                xdo("keyup","ctrl+s")
        # Verify the full-width Name field, including spaces, is editable and
        # does not modify the instance transform. Preserve a visual capture.
        before_name_place=placement_values()["place"]
        edit_scene_inline(1100,438,3,-1,"Named Scene Actor","scene instance name")
        wait_for(lambda:placement_values().get("instanceName")=="Named Scene Actor","inline instance name saved")
        assert placement_values()["place"]==before_name_place,"Name edit changed instance placement"
        capture("08a-scene-details-name")
        # Default details panel starts at y=394. Edit only the X location field.
        old_xyz=[float(v) for v in placement_values()["place"].split(",")]
        edit_scene_inline(1025,501,0,0,"2.5","scene X location")
        wait_for(lambda:abs(float(placement_values()["place"].split(",")[0])-2.5)<0.0001,"inline X location edit")
        new_xyz=[float(v) for v in placement_values()["place"].split(",")]
        assert new_xyz[1:]==old_xyz[1:],"Axis edit changed unrelated coordinates"
        select_view(178,"scene viewport Front","front orthographic viewport")
        capture("08a-scene-front")
        select_view(206,"scene viewport Right","right orthographic viewport")
        capture("08a-scene-right")
        select_view(122,"scene viewport Perspective","restore perspective viewport")
        select_view(234,"scene four viewports enabled","four simultaneous native viewports")
        capture("08a-scene-four-viewports")
        front_count=log.read_text(errors="replace").count("scene viewport Front")
        xdo("mousemove","--window",window,350,400); xdo("click",4)
        wait_for(lambda:log.read_text(errors="replace").count("scene viewport Front")>front_count,"wheel activates Front without left click")
        right_count=log.read_text(errors="replace").count("scene viewport Right")
        xdo("mousemove","--window",window,800,400); xdo("mousedown",3)
        try:
            wait_for(lambda:log.read_text(errors="replace").count("scene viewport Right")>right_count,"RMB activates Right without left click")
        finally:
            xdo("mouseup",3)
        capture("08a-scene-four-viewports-active")
        select_view(122,"scene viewport Perspective","exit four viewport mode")
        # Exercise native ray preview controls even on raster-only CI hardware.
        # Restore defaults so subsequent scene interactions remain unchanged.
        select_view(374,"scene ray preview enabled","enable editor-only ray preview")
        capture("08a-scene-ray-preview")
        select_view(402,"scene ray reflections disabled","disable preview reflections")
        select_view(430,"scene ray samples 8","increase preview samples")
        select_view(430,"scene ray samples 16","maximum preview samples")
        select_view(430,"scene ray samples 1","minimum preview samples")
        select_view(430,"scene ray samples 4","restore preview samples")
        select_view(458,"scene ray occlusion disabled","disable preview occlusion")
        select_view(458,"scene ray occlusion enabled","restore preview occlusion")
        select_view(402,"scene ray reflections enabled","restore preview reflections")
        select_view(374,"scene ray preview disabled","restore raster preview")
        click(1240,410)
        capture("08a-scene-class-details")
        click(1240,410)
        click(100,268); click(100,268)
        capture("08a-scene-light-palette")
        # Cycle category back to All.
        click(100,268); click(100,268); click(100,268)
        # Folder assignment is editor-only and must not alter project bytes.
        saved_scene=json.loads(path.read_text())
        click(1020,372)
        xdo("type","--delay",40,"Environment/Props")
        key("Return")
        organization=own/saved_scene["assetRoot"]/"studio-scene-organization.json"
        wait_for(lambda:organization.is_file() and any(v["path"]=="Environment/Props" for v in json.loads(organization.read_text()).get("folders",[])),"persist nested Outliner folder")
        assert json.loads(path.read_text())==saved_scene,"Editor folder changed runtime graph data"
        capture("08a-scene-outliner-folder")
        select_outliner_mode("Outliner Layers","switch independent layer organization")
        click(1020,372)
        xdo("type","--delay",40,"Gameplay")
        key("Return")
        wait_for(lambda:any(v["path"]=="Gameplay" for v in json.loads(organization.read_text()).get("layers",[])),"persist actor layer")
        assert any(v["path"]=="Environment/Props" for v in json.loads(organization.read_text()).get("folders",[])),"Layer assignment removed folder"
        assert json.loads(path.read_text())==saved_scene,"Editor layer changed runtime graph data"
        capture("08a-scene-layers")
        # Filter by the layer path so the first visible row is the layer header.
        click(1100,123)
        xdo("type","--delay",40,"Gameplay")
        key("Return")
        # A visibility edit rebuilds the native preview synchronously. A saved
        # JSON flag is not evidence that the next input frame has been presented.
        # Wait for the actual eye/lock icon to repaint as well as the saved flag.
        def layer_icon(x):
            conn.sync()
            win=conn.create_resource_object("window",window)
            return win.get_image(x-9,148,18,18,X.ZPixmap,0xffffffff).data
        eye_before=layer_icon(1238)
        confirmed_click(1238,157,lambda:any(v.endswith("/layer/Gameplay") for v in json.loads(organization.read_text()).get("hiddenLayers",[])),"hide entire layer")
        wait_for(lambda:layer_icon(1238)!=eye_before,"present hidden layer icon")
        lock_before=layer_icon(1263)
        confirmed_click(1263,157,lambda:any(v.endswith("/layer/Gameplay") for v in json.loads(organization.read_text()).get("lockedLayers",[])),"lock entire layer")
        wait_for(lambda:layer_icon(1263)!=lock_before,"present locked layer icon")
        assert json.loads(path.read_text())==saved_scene,"Layer flags modified project runtime graph"
        capture("08a-scene-layer-flags")
        hidden_icon=layer_icon(1238)
        confirmed_click(1238,157,lambda:not json.loads(organization.read_text()).get("hiddenLayers"),"restore layer visibility")
        wait_for(lambda:layer_icon(1238)!=hidden_icon,"present restored layer icon")
        locked_icon=layer_icon(1263)
        confirmed_click(1263,157,lambda:not json.loads(organization.read_text()).get("lockedLayers"),"restore layer lock")
        wait_for(lambda:layer_icon(1263)!=locked_icon,"present unlocked layer icon")
        assert json.loads(path.read_text())==saved_scene,"Restoring layer flags modified project runtime graph"
        click(1100,123)
        for _ in "Gameplay": key("BackSpace")
        key("Return")
        # The procedural authoring update adds Script objects between Layers and Folders.
        select_outliner_mode("Outliner Script objects","switch to procedural Script objects")
        capture("08a-scene-script-objects")
        select_outliner_mode("Outliner Folders","return to placed actor folders")
        assert json.loads(path.read_text())==saved_scene,"Script objects view changed runtime graph data"
        # Drag an actor below the next sibling, then move it back above that sibling.
        # Both operations must preserve runtime graph bytes and persist editor-only ordering.
        assigned={v["id"] for v in json.loads(organization.read_text()).get("folders",[]) if v["path"]}
        root_ids=[n["id"] for g in saved_scene["graphs"] if g["name"]=="onEnter" for n in g["nodes"] if n["kind"]=="actor:spawn-asset" and g["owner"]+"/"+n["id"] not in assigned]
        assert len(root_ids)>=3
        before_order=json.loads(path.read_text())
        def order_ids():
            return [v.split("/")[-1] for v in json.loads(organization.read_text()).get("folderOrder",[])]
        def acknowledged_outliner_drag(actor_id, y1, y2, expected, label, ghost=False):
            armed = "Outliner drag armed " + actor_id
            before = log.read_text(errors="replace")
            armed_count = before.count(armed)
            active_count = before.count("Outliner drag active")
            released_count = before.count("workspace mouse released")
            drop_count = before.count("Outliner drop ")
            xdo("mousemove","--window",window,1080,y1)
            time.sleep(0.15)
            xdo("mousedown",1)
            try:
                wait_for(lambda:log.read_text(errors="replace").count(armed)>armed_count,
                         "correct actor armed: "+label)
                xdo("mousemove","--window",window,1080,y2)
                wait_for(lambda:log.read_text(errors="replace").count("Outliner drag active")>active_count,
                         "drag active: "+label)
                if ghost:
                    capture("08a-outliner-insertion-ghost")
            finally:
                xdo("mouseup",1)
            wait_for(lambda:log.read_text(errors="replace").count("Outliner drop ")>drop_count,
                     "Outliner receives release: "+label)
            wait_for(lambda:order_ids()[:2]==expected,label)
            wait_for(lambda:log.read_text(errors="replace").count("workspace mouse released")>released_count,"editor sampled drag release")
            assert json.loads(path.read_text())==before_order,"Outliner order changed runtime document"
        acknowledged_outliner_drag(root_ids[0],157,195,[root_ids[1],root_ids[0]],"drop actor after sibling",True)
        acknowledged_outliner_drag(root_ids[0],185,147,root_ids[:2],"drop actor before sibling")
        # The scene divider changes the persistent editor layout, not the project document.
        layout_file=own/"blueprint-editor-layout.json"
        def resize_scene_divider(start,end):
            before=log.read_text(errors="replace")
            armed=before.count("scene divider armed 1")
            committed=before.count("scene divider committed 1")
            preview="scene divider preview 1 "+format(end,".3f")
            previews=before.count(preview)
            xdo("mousemove","--window",window,start,320)
            time.sleep(0.15)
            xdo("mousedown",1)
            try:
                wait_for(lambda:log.read_text(errors="replace").count("scene divider armed 1")>armed,"native scene divider press")
                xdo("mousemove","--window",window,end,320)
                wait_for(lambda:log.read_text(errors="replace").count(preview)>previews,"native scene divider live resize")
            finally:
                xdo("mouseup",1)
            wait_for(lambda:log.read_text(errors="replace").count("scene divider committed 1")>committed,"native scene divider release")
            wait_for(lambda:layout_file.is_file() and abs(json.loads(layout_file.read_text()).get("sceneLeft",0)-end)<5,"scene divider persistence")
            assert json.loads(path.read_text())==before_order,"Scene divider changed the project document"
        resize_scene_divider(224,260)
        capture("08b-resized-scene")
        resize_scene_divider(260,224)
        click(553,53)
        wait_for(lambda:log.read_text(errors="replace").count("preview started: Screen")>=2,"play from Scene")
        key("Escape")
        wait_for(lambda:logged("restored preview origin Scene"),"return to originating Scene tab")
        capture("08c-scene-return-from-play")
        click(455,53)
        time.sleep(0.5)
        # The searchable single-column palette starts at client y=156.
        # The Page Root row starts at y=392 with the default 720p layout.
        drag(67,169,170,405)
        wait_for(lambda:logged("palette request column, parent <root>"),"drag from palette to Page Root")
        wait_for(lambda:logged("added widget item-1 (column)"),"native widget insertion")
        key("ctrl+s")
        def dragged_widget_saved():
            assets=json.loads(path.read_text()).get("visualAssets",[])
            return any(a["kind"]=="widget" and any(isinstance(item,dict) and "column" in item for item in json.loads(a["source"])) for a in assets)
        wait_for(dragged_widget_saved,"dragged widget saved")
        capture("09-integrated-ui")
        click(553,53)
        wait_for(lambda:log.read_text(errors="replace").count("preview started: Screen")>=3,"play from UMG")
        key("Escape")
        wait_for(lambda:logged("restored preview origin UMG"),"return to originating UMG tab")
        capture("09a-umg-return-from-play")
        # Direct palette/hierarchy Float buttons, rather than only the global
        # floating-tool manager. Dock via the actual native window control.
        main_window=window
        def find_widget_tool(title):
            try:
                return int(xdo("search","--onlyvisible","--name","^"+title+"$").splitlines()[0])
            except (subprocess.CalledProcessError,IndexError,ValueError):
                return None
        for title,button_x in (("Widget Palette",228),("Widget Hierarchy",304)):
            click(button_x,357)
            wait_for(lambda:find_widget_tool(title),"direct "+title+" float")
            window=find_widget_tool(title)
            xdo("windowfocus","--sync",window)
            capture("09-float-"+title.replace(" ","-"))
            click(430,545)
            wait_for(lambda:not find_widget_tool(title),"direct "+title+" dock")
            window=main_window
            xdo("windowfocus","--sync",window)
        click(290,53)
        key("ctrl+s")
        wait_for(lambda:any(g.get("widgetAsset") and g["name"].startswith("WidgetGraph_") for g in json.loads(path.read_text())["graphs"]),"save newly created widget graph")
        project=json.loads(path.read_text())
        # Modeless X11 panels must open, resize and close without closing Studio.
        studio_window=window
        key("ctrl+shift+p")
        def find_tool(title):
            try:
                return int(xdo("search","--onlyvisible","--name",title).splitlines()[0])
            except (subprocess.CalledProcessError,IndexError,ValueError):
                return None
        wait_for(lambda:find_tool("^Window / Floating panels$"),"native floating panel manager")
        manager=find_tool("^Window / Floating panels$")
        window=manager
        xdo("windowfocus","--sync",window)
        click(60,131) # My Blueprint
        click(25,545) # Open panel
        wait_for(lambda:find_tool("^My Blueprint$"),"native floating graph navigation")
        window=find_tool("^My Blueprint$")
        xdo("windowsize",window,600,480)
        time.sleep(0.5)
        assert conn.create_resource_object("window",window).get_geometry().width==600
        capture("09b-detached-graph-panel")
        click(460,465) # Dock / close
        wait_for(lambda:not find_tool("^My Blueprint$"),"close floating graph navigation")
        window=manager
        xdo("windowfocus","--sync",window)
        click(60,55)
        xdo("type","--delay",40,"Scene Instance Details")
        click(60,86)
        click(25,545)
        wait_for(lambda:find_tool("^Scene Instance Details$"),"native floating scene details")
        window=find_tool("^Scene Instance Details$")
        xdo("windowsize",window,620,480)
        time.sleep(0.5)
        assert conn.create_resource_object("window",window).get_geometry().width==620
        capture("09c-detached-scene-details")
        click(500,465)
        wait_for(lambda:not find_tool("^Scene Instance Details$"),"dock scene details")
        window=manager
        click(450,545)
        wait_for(lambda:not find_tool("^Window / Floating panels$"),"close panel manager")
        window=studio_window
        xdo("windowfocus","--sync",window)
        assert json.loads(path.read_text())==project
        # Delete is a confirmed, recoverable action and must not erase media.
        click(77,18); click(77,48)
        time.sleep(0.5)
        click(1205,180)
        capture("10-delete-confirmation")
        click(590,415)
        assert path.is_file()
        click(1205,180)
        click(770,415)
        wait_for(lambda:not path.exists() and logged("project deleted: First Person Test"),"delete project")
        archives=list(own.glob("blueprint-deleted-*-First Person Test.bp.json.bak"))
        assert len(archives)==1 and json.loads(archives[0].read_text())==project
        assert (own/project["assetRoot"]/"_global/model/robot.glb").stat().st_size>0
        click(140,282)  # Import & recover
        click(500,180)
        wait_for(lambda:logged("Opened recovery archive "+archives[0].name),"recover deleted project")
        print("Native Redux tile, project library, template, preview, export, reopen and recoverable delete passed.",flush=True)
    except Exception:
        if window is not None and process.poll() is None:
            try: capture("failure-state")
            except Exception: pass
        raise
    finally:
        if window is not None and "browser_window" in locals() and window != browser_window:
            try: xdo("windowclose",window)
            except subprocess.CalledProcessError: pass
        process.terminate()
        process.wait(timeout=10)
        conn.close()
        print(log.read_text(errors="replace"))
