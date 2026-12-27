#!/usr/bin/env python3
"""Prepare a new OG Xbox Redux development title, optionally upload to a NEW FTP folder."""
import argparse
import ftplib
import getpass
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import sys
import hashlib
import secrets
import struct
import zipfile
import zlib

INVALID_FATX = set('"+,/:;<=>?[]\\|*')


def fatx_component(name):
    if (not name or name in (".", "..") or len(name) > 42
            or name[-1] in " ."
            or any(ord(c) < 32 or ord(c) > 126 or c in INVALID_FATX for c in name)):
        raise ValueError(f"Not a portable FATX component: {name!r}")
    return name


def tree_entries(root):
    """Validate before copying or uploading; never follow links or case collisions."""
    if root.is_symlink() or not root.is_dir():
        raise ValueError("Deployment root must be a real directory.")
    seen = set()
    entries = []
    for entry in sorted(root.rglob("*")):
        relative = entry.relative_to(root)
        if entry.is_symlink() or not (entry.is_file() or entry.is_dir()):
            raise ValueError(f"Unsupported source entry: {entry}")
        for part in relative.parts:
            fatx_component(part)
        if len(str(relative)) > 220:
            raise ValueError(f"Path too long for Xbox deployment: {relative}")
        key = relative.as_posix().lower()
        if key in seen:
            raise ValueError(f"Case-insensitive collision: {relative}")
        seen.add(key)
        entries.append((entry, relative))
    return entries


def overlay(source, destination):
    """Never silently replace a different runtime file."""
    for entry, relative in tree_entries(source):
        target = destination / relative
        if entry.is_dir():
            target.mkdir(parents=True, exist_ok=True)
        else:
            target.parent.mkdir(parents=True, exist_ok=True)
            if target.exists():
                if not target.is_file() or entry.read_bytes() != target.read_bytes():
                    raise ValueError(f"Conflicting runtime/media file: {relative}")
            else:
                shutil.copy2(entry, target)


ENGINE_ASSETS = frozenset(("ai.as", "scene.as", "states.as", "menu.as", "freesans.sfn", "certificates.pem"))
GAME_ID = re.compile(r"(?:blueprint-game|bp-game-[0-9a-f]{16})\Z")
SCRIPT_TOKENS = re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"')
SHARED_REFERENCE = re.compile(r"(global|shared):([A-Za-z0-9_./ -]+)\Z")


def export_manifest(export, start):
    path = export / "game.json"
    if not path.exists():
        # Old native exports are still usable; they lack a persistent project identity.
        return {"title": "Blueprint Game", "folder": "blueprint-game", "home": start}
    if not path.is_file() or path.is_symlink():
        raise ValueError("Invalid exported game manifest.")
    manifest = json.loads(path.read_text(encoding="utf-8"))
    if (not isinstance(manifest, dict) or not isinstance(manifest.get("title"), str)
            or not manifest["title"].strip() or not isinstance(manifest.get("folder"), str)
            or not GAME_ID.fullmatch(manifest["folder"])):
        raise ValueError("Invalid exported game identity.")
    return {"title": manifest["title"], "folder": manifest["folder"], "home": start}


def shared_references(file):
    """Find concrete string-literal paths, including JSON stored in generated scripts."""
    if file.suffix.lower() not in (".as", ".json"):
        return
    if file.stat().st_size > 8 * 1024 * 1024:
        raise ValueError(f"Dependency scan exceeds 8 MiB: {file.name}")
    source = file.read_text(encoding="utf-8-sig")
    def visit(value, depth=0):
        if depth > 32:
            raise ValueError("Asset dependency JSON exceeds nesting limit.")
        if isinstance(value, dict):
            for child in value.values():
                yield from visit(child, depth+1)
        elif isinstance(value, list):
            for child in value:
                yield from visit(child, depth+1)
        elif isinstance(value, str):
            match = SHARED_REFERENCE.fullmatch(value)
            if match:
                scope, relative = match.groups()
                parts = relative.split("/")
                if scope == "global" and relative in ENGINE_ASSETS:
                    return
                if any(not part or part in (".", "..") for part in parts):
                    return  # Directory prefixes are not individual file dependencies.
                for part in parts:
                    fatx_component(part)
                # A directory used by Assets::list is not a concrete asset reference.
                if Path(relative).suffix:
                    yield relative
            elif value.lstrip().startswith(("{", "[")):
                try:
                    nested = json.loads(value)
                except ValueError:
                    return
                yield from visit(nested, depth+1)
    if file.suffix.lower() == ".json":
        try:
            value = json.loads(source)
        except ValueError:
            return  # Some native assets are permissive JSON; runtime validates these.
        yield from visit(value)
    else:
        for token in SCRIPT_TOKENS.finditer(source):
            value = token.group()
            if value.startswith('"'):
                try:
                    value = json.loads(value)
                except ValueError:
                    continue
                yield from visit(value)


def stage_shared_dependencies(game, runtime_media, game_id):
    """Copy referenced cooked showcase assets, never the whole showcase.

    Explicit project files win. Files are scanned transitively for additional
    shared: references. Dynamic paths must be imported into project shared media.
    """
    roots = [runtime_media / "showcase" / "shared"]
    old_manifest = runtime_media / "game.json"
    if old_manifest.is_file():
        old = json.loads(old_manifest.read_text(encoding="utf-8"))
        if isinstance(old, dict) and old.get("folder") == game_id:
            roots.append(runtime_media / game_id / "shared")
    shared = game / "shared"
    pending = [p for p in game.rglob("*") if p.is_file()]
    scanned = set()
    imported = 0
    while pending:
        file = pending.pop()
        if file in scanned:
            continue
        scanned.add(file)
        for relative in shared_references(file):
            dest = shared.joinpath(*relative.split("/"))
            if dest.is_file():
                pending.append(dest)
                continue
            source = next((root.joinpath(*relative.split("/")) for root in roots
                           if root.joinpath(*relative.split("/")).is_file()), None)
            if source is None:
                raise ValueError(f"Missing shared asset: {relative}. Import it into the project before deployment.")
            imported += 1
            if imported > 4096:
                raise ValueError("Too many referenced shared assets.")
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, dest)
            pending.append(dest)


# The end of a single-XBE game: see engine/base/baked_media.h, which reads it and must agree.
PACK_MAGIC = b"NXPACK01"
PACK_FOOTER = struct.Struct("<8sQQII8s")
READER_MARKER = b"NexgenBakedMediaReader1"
PACKAGES = ("folder", "zip", "xbe", "iso")


def strip_media(xbe):
    """The executable without any media baked into it, so that baking again never piles up."""
    if len(xbe) >= PACK_FOOTER.size:
        magic, start, _, _, _, end = PACK_FOOTER.unpack(xbe[-PACK_FOOTER.size:])
        if magic == end == PACK_MAGIC and start <= len(xbe):
            return xbe[:start]
    return xbe


def bake_media(xbe, media, output):
    """Write one XBE holding the runtime and everything in its media folder."""
    base = strip_media(xbe.read_bytes())
    if not base.startswith(b"XBEH"):
        raise ValueError("The runtime's default.xbe is not an original Xbox executable.")
    if READER_MARKER not in base:
        raise ValueError("This Xbox runtime cannot read media from inside its XBE. "
                         "Use a runtime built from the same version as this Studio, or build a folder instead.")
    entries = tree_entries(media)
    index = []
    with output.open("wb") as stream:
        stream.write(base)
        stream.write(bytes(-len(base) % 2048))
        start = stream.tell()
        for entry, relative in entries:
            name = relative.as_posix().encode("ascii")
            if entry.is_dir():
                index.append((name, 1, 0, 0))
                continue
            data = entry.read_bytes()
            stream.write(bytes(-stream.tell() % 16))
            index.append((name, 0, stream.tell(), len(data)))
            stream.write(data)
        at = stream.tell()
        for name, folder, offset, size in index:
            stream.write(struct.pack("<HBBQI", len(name), folder, 0, offset, size) + name)
        length = stream.tell() - at
        stream.write(PACK_FOOTER.pack(PACK_MAGIC, start, at, length, len(index), PACK_MAGIC))
        if stream.tell() >= 2**32:
            raise ValueError("The game is over 4 GB, more than one file on an Xbox disk can be.")


def name_title(xbe, title, game):
    """Put the game's own name and ID in the XBE's certificate, so dashboards and saves tell games apart."""
    data = bytearray(xbe.read_bytes())
    if len(data) < 0x11C or data[:4] != b"XBEH":
        return False
    base, certificate = struct.unpack_from("<I", data, 0x104)[0], struct.unpack_from("<I", data, 0x118)[0]
    at = certificate - base
    if at < 0 or at + 0x5C > len(data):
        return False
    number = 0x4E581000 | (zlib.crc32(game.encode("utf-8")) & 0x0FFF)
    struct.pack_into("<I", data, at + 8, number)
    wide = title.encode("utf-16-le")[:78]
    if len(wide) >= 2 and 0xD8 <= wide[-1] <= 0xDB:
        wide = wide[:-2]  # never half of a surrogate pair
    data[at + 0x0C:at + 0x5C] = wide.ljust(80, b"\0")
    xbe.write_bytes(bytes(data))
    return True


def mirror(source, destination):
    """Make destination match source, leaving unchanged files untouched so the cooker can skip them."""
    destination.mkdir(parents=True, exist_ok=True)
    wanted = {relative.as_posix(): entry for entry, relative in tree_entries(source)}
    for existing in sorted(destination.rglob("*"), reverse=True):
        relative = existing.relative_to(destination).as_posix()
        entry = wanted.get(relative)
        if entry is None or entry.is_dir() != existing.is_dir():
            if existing.is_dir():
                shutil.rmtree(existing)
            elif existing.exists():
                existing.unlink()
    for relative, entry in sorted(wanted.items()):
        target = destination / relative
        if entry.is_dir():
            target.mkdir(exist_ok=True)
        elif not target.is_file() or target.read_bytes() != entry.read_bytes():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(entry, target)


def find_xdvdfs():
    found = shutil.which("xdvdfs")
    if found:
        return found
    for root in (os.environ.get("RXDK"), "C:\\ProgramData\\RXDK"):
        for name in ("xdvdfs.exe", "xdvdfs"):
            if root and (Path(root) / "tools" / name).is_file():
                return str(Path(root) / "tools" / name)
    raise ValueError("A disc image needs the xdvdfs tool (part of RXDK). Install it, or build a folder, zip or XBE.")


def write_zip(title, archive, folder):
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as out:
        for entry, relative in tree_entries(title):
            out.write(entry, folder + "/" + relative.as_posix())


def prepare(export, runtime, output, cooker, start, development, package="folder", cache=None):
    if package not in PACKAGES:
        raise ValueError("Choose a package: " + ", ".join(PACKAGES))
    if development and package != "folder":
        raise ValueError("Debug builds are folders only; zip, XBE and disc images are release builds.")
    beside = {"zip": Path(str(output) + ".zip"), "iso": Path(str(output) + ".iso")}.get(package)
    if output.exists() or (beside and beside.exists()):
        raise ValueError("Output must be a new folder.")
    disc_tool = find_xdvdfs() if package == "iso" else None
    if not export.is_dir() or not runtime.is_dir():
        raise ValueError("Export and runtime must be directories.")
    if not (runtime / "default.xbe").is_file() or not (runtime / "media").is_dir():
        raise ValueError("Select the extracted original Xbox Redux package with default.xbe and media/.")
    for source in (export, runtime):
        if output.resolve().is_relative_to(source.resolve()):
            raise ValueError("Output must be outside both input folders.")
    tree_entries(export)
    tree_entries(runtime)
    manifest = export_manifest(export, start)
    game = manifest["folder"]
    screens = []
    for directory in sorted(export.iterdir()):
        if directory.name == "game.json":
            continue
        if directory.name in ("_global", "shared"):
            if not directory.is_dir() or directory.is_symlink():
                raise ValueError("Invalid shared media folder.")
            continue
        if not directory.is_dir() or directory.is_symlink():
            raise ValueError(f"Unexpected export entry: {directory.name}")
        fatx_component(directory.name)
        if not (directory / "main.as").is_file() or not (directory / "screen.json").is_file():
            raise ValueError(f"Incomplete native export: {directory.name}")
        screen_manifest = json.loads((directory / "screen.json").read_text(encoding="utf-8"))
        if not isinstance(screen_manifest, dict):
            raise ValueError(f"Invalid screen manifest: {directory.name}")
        screens.append(directory.name)
    if not screens:
        raise ValueError("No native exported screens.")
    if start not in screens:
        raise ValueError("Choose an exported screen with --start: " + ", ".join(screens))
    if not (runtime / "media" / "engine").is_dir():
        raise ValueError("Select a Redux runtime with the new media/engine layout; update older runtime packages first.")
    if (export / "_global").is_dir() and (export / "shared").is_dir():
        raise ValueError("Ambiguous export: both _global and shared folders exist.")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".redux-stage-", dir=output.parent) as temporary:
        work = Path(temporary)
        raw, cooked, title = work / "raw", work / "staged", work / "title"
        (raw / game).mkdir(parents=True)
        for screen in screens:
            shutil.copytree(export / screen, raw / game / screen)
        shared = export / ("shared" if (export / "shared").is_dir() else "_global")
        if shared.is_dir():
            shutil.copytree(shared, raw / game / "shared")
        (raw / "game.json").write_text(json.dumps(manifest, ensure_ascii=False) + "\n", encoding="utf-8")
        # With a cache, only what changed since the last build is cooked again.
        store = cache or work / "cache"
        mirror(raw, store / "raw")
        subprocess.run([str(cooker.resolve()), "--platform", "xboxog", str(store / "raw"), str(store / "cooked")], check=True)
        shutil.copytree(store / "cooked", cooked, ignore=shutil.ignore_patterns(".cooked", ".cooked-files"))
        stage_shared_dependencies(cooked / game, runtime / "media", game)
        shutil.copytree(runtime, title)
        media = title / "media"
        for marker in media.iterdir():
            if marker.is_dir() and (marker.name in ("debug", "dev", "tour", "trial", "demo", "clean", "null") or marker.name.startswith("screen-")):
                if any(marker.iterdir()):
                    raise ValueError(f"Runtime contains a nonempty startup marker: {marker.name}")
                marker.rmdir()
        # The installed engine remains authoritative. Showcase demos are not a game dependency.
        previous_game = "showcase"
        existing_manifest = media / "game.json"
        if existing_manifest.is_file():
            prior = json.loads(existing_manifest.read_text(encoding="utf-8"))
            if not isinstance(prior, dict) or not isinstance(prior.get("folder"), str):
                raise ValueError("Invalid runtime game manifest.")
            previous_game = fatx_component(prior["folder"])
            if previous_game.lower() in ("engine", "debug", "dev", "tour", "trial", "demo", "clean", "null"):
                raise ValueError("Runtime manifest uses a reserved folder.")
        for name in {"showcase", "blueprint-game", game, previous_game}:
            existing = media / name
            if existing.is_dir():
                shutil.rmtree(existing)
        existing_manifest = media / "game.json"
        if existing_manifest.is_file():
            existing_manifest.unlink()
        overlay(cooked, media)
        for identity in ("studio-install.id", "studio-launch.key"):
            existing = media / identity
            if existing.exists():
                if not existing.is_file():
                    raise ValueError("Unexpected launch identity directory.")
                existing.unlink()
        # game.json already opens the selected home screen; a screen marker would push it twice.
        if development:
            (media / "debug").mkdir()
            (media / "dev").mkdir()
            (media / "studio-install.id").write_text(secrets.token_hex(16), encoding="ascii")
            (media / "studio-launch.key").write_text(secrets.token_hex(16), encoding="ascii")
        tree_entries(title)
        if not development:
            name_title(title / "default.xbe", manifest["title"], game)
        finished = None
        if package == "xbe":
            single = work / "single"
            single.mkdir()
            bake_media(title / "default.xbe", media, single / "default.xbe")
            title = single
        elif package == "zip":
            finished = work / "title.zip"
            write_zip(title, finished, output.name)
        elif package == "iso":
            finished = work / "title.iso"
            subprocess.run([disc_tool, "pack", str(title), str(finished)], check=True)
        # The staging folder is on the same filesystem. Never overwrite an
        # existing requested output or reuse an incomplete previous build.
        if output.exists() or (beside and beside.exists()):
            raise ValueError("Output appeared during preparation.")
        title.rename(output)
        if finished:
            finished.rename(beside)
    if package == "xbe":
        return output / "default.xbe"
    return beside or output


def remote_folder(path):
    if not isinstance(path, str) or not path.startswith("/") or len(path) > 210:
        raise ValueError("Enter an absolute Xbox FTP folder, e.g. /F/1test/Redux.")
    parts = path.split("/")[1:]
    if len(parts) < 2 or not re.fullmatch(r"[EFGefg]", parts[0]):
        raise ValueError("Choose a title folder on E, F or G, not a partition root or system drive.")
    for part in parts[1:]:
        fatx_component(part)
    return "/" + "/".join([parts[0].upper(), *parts[1:]])


def upload_new(title, host, port, user, password, destination):
    destination = remote_folder(destination)
    entries = tree_entries(title)
    # FTP is plaintext: explicit user invocation on a trusted LAN only.
    with ftplib.FTP() as ftp:
        ftp.connect(host, port, timeout=15)
        ftp.login(user, password)
        ftp.set_pasv(True)
        # Some dashboard servers treat MKD on an existing folder as success.
        # Probe first and fail closed on ambiguous errors.
        try:
            ftp.cwd(destination)
        except ftplib.error_perm as error:
            if not str(error).startswith("550"):
                raise
        else:
            raise ValueError("Remote title folder already exists; choose a new folder.")
        for _, relative in entries:
            if len(destination + "/" + relative.as_posix()) > 240:
                raise ValueError(f"Remote path is too long: {relative}")
        # Create missing parent folders, leaving existing parents untouched.
        parts = destination.split("/")[1:]
        ftp.cwd("/" + parts[0])  # never create a drive/partition
        for end in range(2, len(parts)):
            parent = "/" + "/".join(parts[:end])
            try:
                ftp.cwd(parent)
            except ftplib.error_perm as error:
                if not str(error).startswith("550"):
                    raise
                ftp.mkd(parent)
                ftp.cwd(parent)
        # Re-check the final directory after making parents.
        try:
            ftp.cwd(destination)
        except ftplib.error_perm as error:
            if not str(error).startswith("550"):
                raise
        else:
            raise ValueError("Remote title folder already exists; choose a new folder.")
        ftp.mkd(destination)
        try:
            for entry, relative in entries:
                if entry.is_dir():
                    ftp.mkd(destination + "/" + relative.as_posix())
            # Upload the executable last, after media, and verify remote sizes.
            files = [(e, r) for e, r in entries if e.is_file()]
            files.sort(key=lambda pair: pair[1].as_posix().lower() == "default.xbe")
            for entry, relative in files:
                path = destination + "/" + relative.as_posix()
                with entry.open("rb") as stream:
                    ftp.storbinary("STOR " + path, stream)
                ftp.voidcmd("TYPE I")
                if ftp.size(path) != entry.stat().st_size:
                    raise RuntimeError(f"Size verification failed: {relative}")
        except Exception:
            print("Upload incomplete. Do not launch it. No remote files were removed.")
            raise


IDENTITY_FILES = ("media/studio-install.id", "media/studio-launch.key")


def digest_file(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(65536), b""):
            h.update(block)
    return h.hexdigest()


def remote_digest(ftp, path):
    h = hashlib.sha256()
    ftp.retrbinary("RETR " + path, h.update)
    return h.hexdigest()


def plan_update(previous, fresh):
    """Only replace existing project media. A changed executable or layout needs a new install."""
    previous, fresh = Path(previous), Path(fresh)
    if not previous.is_dir() or not fresh.is_dir():
        raise ValueError("Both prepared titles must exist.")
    old = {r.as_posix(): (p, p.is_dir()) for p, r in tree_entries(previous)}
    new = {r.as_posix(): (p, p.is_dir()) for p, r in tree_entries(fresh)}
    if old.keys() != new.keys() or any(old[k][1] != new[k][1] for k in old):
        raise ValueError("Files or folders were added/removed. Install a new title instead.")
    changes = []
    manifest = previous / "media" / "game.json"
    prefixes = ("media/showcase/", "media/global/")
    if manifest.is_file():
        info = json.loads(manifest.read_text(encoding="utf-8"))
        if not isinstance(info, dict) or not isinstance(info.get("folder"), str) or not GAME_ID.fullmatch(info["folder"]):
            raise ValueError("Invalid installed Blueprint game identity. Install a new title.")
        prefixes = ("media/" + info["folder"] + "/",)
    for name in sorted(old):
        if old[name][1] or name in IDENTITY_FILES:
            continue
        before, after = digest_file(old[name][0]), digest_file(new[name][0])
        if before == after:
            continue
        if not name.startswith(prefixes):
            raise ValueError("Runtime or startup configuration changed. Install a new title.")
        changes.append((name, old[name][0], new[name][0], before, after))
    for name in IDENTITY_FILES:
        for root in (previous, fresh):
            if not re.fullmatch(r"[0-9a-f]{32}", (root / name).read_text(encoding="ascii")):
                raise ValueError("Missing development title identity; install a new title.")
    return changes


def upload_update(previous, fresh, host, port, user, password, destination):
    """Dashboard-only update: stage and verify, then swap existing files.
    On interruption, leave recovery copies rather than guessing remote state.
    """
    destination = remote_folder(destination)
    changes = plan_update(previous, fresh)
    token = secrets.token_hex(12)
    staged = []
    with ftplib.FTP() as ftp:
        ftp.connect(host, port, timeout=15)
        ftp.login(user, password)
        ftp.set_pasv(True)
        for name in IDENTITY_FILES:
            if remote_digest(ftp, destination + "/" + name) != digest_file(previous / name):
                raise ValueError("Remote title identity differs from the last successful install.")
        # Verify all old files to be replaced before making any remote change.
        for name, _, _, before, _ in changes:
            if remote_digest(ftp, destination + "/" + name) != before:
                raise ValueError("Remote file was changed outside Studio: " + name)
        try:
            for index, (name, _, local, _, after) in enumerate(changes):
                target = destination + "/" + name
                parent = target.rsplit("/", 1)[0]
                temporary = parent + "/bp-" + token + "-" + str(index) + ".tmp"
                backup = parent + "/bp-" + token + "-" + str(index) + ".bak"
                if max(len(target), len(temporary), len(backup)) > 240:
                    raise ValueError("Remote update path is too long: " + name)
                # Random per-operation names are not reused, and both transfers
                # and swaps occur only after the user has exited the title.
                with local.open("rb") as stream:
                    ftp.storbinary("STOR " + temporary, stream)
                if remote_digest(ftp, temporary) != after:
                    raise RuntimeError("Staged file verification failed: " + name)
                staged.append((target, temporary, backup, after))
            for target, temporary, backup, after in staged:
                ftp.rename(target, backup)
                ftp.rename(temporary, target)
                if remote_digest(ftp, target) != after:
                    raise RuntimeError("Installed file verification failed: " + target)
            # Keep backups until every changed file is verified. Do not
            # blindly overwrite or remove anything after an ambiguous failure.
            for _, _, backup, _ in staged:
                ftp.delete(backup)
        except Exception as error:
            raise RuntimeError("Update incomplete; do not launch. Recovery files may remain "
                               "(bp-" + token + "-*.bak/.tmp). Install a fresh title or recover manually. "
                               + str(error)) from error
    # Retain the original identity in the newly cooked local baseline.
    for name in IDENTITY_FILES:
        shutil.copyfile(previous / name, fresh / name)
    return len(changes)


def run_request(request_file):
    """Studio sends public settings via JSON, FTP password only via stdin."""
    path = Path(request_file)
    result = path.with_name("result.json")
    def report(ok, message):
        fresh = result.with_suffix(".new")
        fresh.write_text(json.dumps({"protocol": 2, "ok": ok, "message": str(message)[:1000]}), encoding="utf-8")
        fresh.replace(result)
    password = ""
    try:
        options = json.loads(path.read_text(encoding="utf-8"))
        if options.get("protocol", 2) != 2:
            raise ValueError("Deployment helper protocol mismatch. Use deploy_xbox.py bundled with this Studio release.")
        password = sys.stdin.readline(258).rstrip("\r\n")
        host = options.get("host", "")
        destination = options.get("remote", "")
        if host:
            remote_folder(destination)
            if not options.get("user") or not password:
                raise ValueError("FTP user and password are required.")
        package = options.get("package", "folder")
        cache = options.get("cache")
        built = prepare(Path(options["export"]), Path(options["runtime"]), Path(options["output"]),
                        Path(options["cook"]), options["start"], not options.get("release", False),
                        package, Path(cache) if cache else None)
        if host:
            try:
                if options.get("previous"):
                    count = upload_update(Path(options["previous"]), Path(options["output"]),
                                          host, 21, options["user"], password, destination)
                    report(True, f"Updated {count} existing files; launch the title from the dashboard.")
                    return 0
                upload_new(Path(options["output"]), host, 21, options["user"], password, destination)
            except Exception as error:
                raise RuntimeError("FTP did not complete; do not launch the remote title. " + str(error)) from error
        report(True, "Installed; launch default.xbe from the dashboard." if host else "Built: " + str(built))
        return 0
    except Exception as error:
        report(False, str(error).replace(password, "[redacted]") if password else str(error))
        return 1


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--request":
        return run_request(sys.argv[2])
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--export", required=True, type=Path)
    parser.add_argument("--runtime", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--cook", required=True, type=Path)
    parser.add_argument("--start", required=True)
    parser.add_argument("--release", action="store_true", help="Do not enable dev/debug startup markers.")
    parser.add_argument("--package", choices=PACKAGES, default="folder",
                        help="folder for FTP, zip of it, one default.xbe holding everything, or a disc image; "
                             "all but folder are release builds")
    parser.add_argument("--cache", type=Path, help="Keep cooked files here, so later builds cook only what changed.")
    parser.add_argument("--ftp-host")
    parser.add_argument("--ftp-port", type=int, default=21)
    parser.add_argument("--ftp-user")
    parser.add_argument("--remote")
    options = parser.parse_args()
    if options.ftp_host and not (options.ftp_user and options.remote):
        parser.error("FTP requires --ftp-user and --remote.")
    if not options.ftp_host and (options.ftp_user or options.remote):
        parser.error("FTP options require --ftp-host.")
    if options.ftp_host:
        remote_folder(options.remote)
    built = prepare(options.export, options.runtime, options.output, options.cook, options.start,
                    not options.release and options.package == "folder", options.package, options.cache)
    print(f"Built {built}; real Xbox compatibility is unverified.")
    if options.ftp_host:
        password = getpass.getpass("FTP password (trusted LAN only): ")
        upload_new(options.output, options.ftp_host, options.ftp_port, options.ftp_user, password, options.remote)
        print("FTP upload complete (file sizes checked). Launch default.xbe manually from the dashboard.")


if __name__ == "__main__":
    sys.exit(main())
