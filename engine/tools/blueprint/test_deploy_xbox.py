import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch, MagicMock
import io
import ftplib
import json
import shutil
from deploy_xbox import bake_media, strip_media, name_title, mirror, PACK_FOOTER, READER_MARKER, fatx_component, remote_folder, tree_entries, overlay, prepare, run_request, upload_new, plan_update, upload_update, IDENTITY_FILES

class DeploymentTests(unittest.TestCase):
    def test_path_constraints(self):
        self.assertEqual(remote_folder("/E/Games/Preview"), "/E/Games/Preview")
        self.assertEqual(remote_folder("/F/1test/Redux"), "/F/1test/Redux")
        self.assertEqual(remote_folder("/f/Redux"), "/F/Redux")
        for path in ("/C/Games/Preview", "/E", "/E/Games/../Other", "/F/Other/Game/", "/F//Game", "F/Game"):
            with self.assertRaises(ValueError):
                remote_folder(path)
        for name in ("", "..", "bad:name", "a"*43, "trailing."):
            with self.assertRaises(ValueError):
                fatx_component(name)

    def test_overlay_refuses_overwrite(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            src, dst = root/"src", root/"dst"
            src.mkdir()
            dst.mkdir()
            (src/"main.as").write_text("new")
            (dst/"main.as").write_text("old")
            with self.assertRaises(ValueError):
                overlay(src, dst)
            self.assertEqual((dst/"main.as").read_text(), "old")

    def test_tree_rejects_invalid_paths(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root/("a"*43)).write_text("invalid")
            with self.assertRaises(ValueError):
                tree_entries(root)

    def test_single_xbe_holds_the_media_and_never_piles_up(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            media = root/"media"
            (media/"engine").mkdir(parents=True)
            (media/"engine"/"menu.as").write_bytes(b"menu")
            base, one, two = root/"base.xbe", root/"one.xbe", root/"two.xbe"
            base.write_bytes(b"XBEH" + READER_MARKER)
            bake_media(base, media, one)
            bake_media(one, media, two)
            self.assertEqual(one.read_bytes(), two.read_bytes())
            data = one.read_bytes()
            self.assertEqual(strip_media(data)[:len(base.read_bytes())], base.read_bytes())
            _, start, at, length, count, _ = PACK_FOOTER.unpack(data[-PACK_FOOTER.size:])
            self.assertEqual((start, count, at + length), (2048, 2, len(data) - PACK_FOOTER.size))
            self.assertIn(b"menu", data[start:at])
            base.write_bytes(b"XBEH an old runtime")
            with self.assertRaisesRegex(ValueError, "cannot read media"):
                bake_media(base, media, one)

    def test_title_goes_in_the_certificate(self):
        with tempfile.TemporaryDirectory() as temp:
            xbe = Path(temp)/"default.xbe"
            data = bytearray(0x400)
            data[:4] = b"XBEH"
            data[0x104:0x108] = (0x10000).to_bytes(4, "little")
            data[0x118:0x11C] = (0x10200).to_bytes(4, "little")
            xbe.write_bytes(data)
            self.assertTrue(name_title(xbe, "My Game", "bp-game-0123456789abcdef"))
            out = xbe.read_bytes()
            self.assertEqual(out[0x20C:0x21A].decode("utf-16-le"), "My Game")
            self.assertEqual(out[0x20B], 0x4E)

    def test_mirror_leaves_unchanged_files_alone(self):
        with tempfile.TemporaryDirectory() as temp:
            source, kept = Path(temp)/"source", Path(temp)/"kept"
            source.mkdir()
            (source/"same.txt").write_text("same")
            (source/"gone.txt").write_text("gone")
            mirror(source, kept)
            before = (kept/"same.txt").stat().st_mtime_ns
            (source/"gone.txt").unlink()
            (source/"same.txt").write_text("same")
            mirror(source, kept)
            self.assertEqual((kept/"same.txt").stat().st_mtime_ns, before)
            self.assertFalse((kept/"gone.txt").exists())

    def test_prepare_development_title(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            export, runtime, output = root/"export", root/"runtime", root/"title"
            (export/"Screen").mkdir(parents=True)
            (export/"Screen"/"main.as").write_text("class Example {}")
            (export/"Screen"/"screen.json").write_text("{}")
            (export/"_global").mkdir()
            (export/"_global"/"project.txt").write_text("shared")
            (runtime/"media"/"showcase").mkdir(parents=True)
            (runtime/"media"/"engine").mkdir()
            (runtime/"media"/"showcase"/"demo.txt").write_text("not game content")
            (runtime/"default.xbe").write_bytes(b"fixture")
            (runtime/"media"/"tour").mkdir()
            def fake_cook(command, check):
                self.assertEqual(command[1:3], ["--platform", "xboxog"])
                self.assertTrue(check)
                shutil.copytree(command[3], command[4])
            with patch("deploy_xbox.subprocess.run", side_effect=fake_cook):
                prepare(export, runtime, output, root/"cook", "Screen", True)
                self.assertFalse((output/"media"/"screen-Screen").exists())
                self.assertTrue((output/"media"/"debug").is_dir())
                self.assertTrue((output/"media"/"dev").is_dir())
                for name in IDENTITY_FILES:
                    self.assertRegex((output/name).read_text(),r"^[0-9a-f]{32}$")
                self.assertFalse((output/"media"/"tour").exists())
                self.assertEqual((output/"media"/"blueprint-game"/"Screen"/"main.as").read_text(), "class Example {}")
                self.assertEqual((output/"media"/"blueprint-game"/"shared"/"project.txt").read_text(), "shared")
                self.assertFalse((output/"media"/"showcase").exists())
                self.assertEqual(json.loads((output/"media"/"game.json").read_text())["home"], "Screen")
                self.assertTrue((runtime/"media"/"tour").is_dir())
                release=root/"release"
                prepare(export,output,release,root/"cook","Screen",False)
                for name in IDENTITY_FILES:
                    self.assertFalse((release/name).exists())
                self.assertFalse((release/"media"/"debug").exists())
                self.assertFalse((release/"media"/"dev").exists())
                with self.assertRaises(ValueError):
                    prepare(export, runtime, output, root/"cook", "Screen", True)

    def test_manifest_identity_and_transitive_shared_assets(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            export, runtime = root/"export", root/"runtime"
            screen = export/"Screen"
            screen.mkdir(parents=True)
            (screen/"screen.json").write_text('{"title":"Home"}')
            (screen/"main.as").write_text('class Game { string path="shared:data/level.json"; } // "shared:missing-comment.wav"')
            identity = "bp-game-1234567890abcdef"
            (export/"game.json").write_text(json.dumps({"title":"A Game","folder":identity,"home":"Screen"}))
            (export/"_global").mkdir()
            (export/"_global"/"local.txt").write_text("project content")
            (runtime/"media"/"engine").mkdir(parents=True)
            showcase = runtime/"media"/"showcase"/"shared"
            (showcase/"data").mkdir(parents=True)
            (showcase/"data"/"level.json").write_text('{"model":"shared:model/robot.glb","font":"global:freesans.sfn"}')
            (showcase/"model").mkdir()
            (showcase/"model"/"robot.glb").write_bytes(b"cooked asset")
            (showcase/"model"/"unused.glb").write_bytes(b"not needed")
            (runtime/"default.xbe").write_bytes(b"fixture")
            def fake_cook(command, check):
                shutil.copytree(command[3], command[4])
            with patch("deploy_xbox.subprocess.run", side_effect=fake_cook):
                output = root/"title"
                prepare(export,runtime,output,root/"cook","Screen",True)
                media = output/"media"
                self.assertEqual(json.loads((media/"game.json").read_text())["folder"],identity)
                self.assertEqual((media/identity/"shared/model/robot.glb").read_bytes(),b"cooked asset")
                self.assertTrue((media/identity/"shared/data/level.json").is_file())
                self.assertFalse((media/identity/"shared/model/unused.glb").exists())
                self.assertFalse((media/"showcase").exists())
                (screen/"main.as").write_text('class Game { string path="shared:model/missing.glb"; }')
                with self.assertRaisesRegex(ValueError,"Missing shared asset"):
                    prepare(export,runtime,root/"failed",root/"cook","Screen",True)
                self.assertFalse((root/"failed").exists())

    def test_native_request_password_not_persisted(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            request = root/"request.json"
            settings = dict(protocol=2, export="export", runtime="runtime", output="output",
                            cook="cook", start="Screen", host="192.168.1.50",
                            remote="/E/Games/Test", user="xbox")
            request.write_text(json.dumps(settings))
            with patch("sys.stdin", io.StringIO("sample-secret\n")), \
                 patch("deploy_xbox.prepare") as stage, \
                 patch("deploy_xbox.upload_new") as upload:
                self.assertEqual(run_request(request), 0)
                stage.assert_called_once()
                upload.assert_called_once_with(Path("output"), "192.168.1.50", 21,
                                               "xbox", "sample-secret", "/E/Games/Test")
            result = root/"result.json"
            self.assertTrue(json.loads(result.read_text())["ok"])
            self.assertEqual(json.loads(result.read_text())["protocol"], 2)
            self.assertNotIn("sample-secret", result.read_text()+request.read_text())
            with patch("sys.stdin", io.StringIO("sample-secret\n")), \
                 patch("deploy_xbox.prepare"), \
                 patch("deploy_xbox.upload_new", side_effect=RuntimeError("sample-secret")):
                self.assertEqual(run_request(request), 1)
            self.assertFalse(json.loads(result.read_text())["ok"])
            self.assertNotIn("sample-secret", result.read_text())

    def test_request_protocol_mismatch_before_cook_or_ftp(self):
        with tempfile.TemporaryDirectory() as temp:
            request = Path(temp)/"request.json"
            request.write_text(json.dumps({"protocol": 999}))
            with patch("deploy_xbox.prepare") as stage, patch("deploy_xbox.upload_new") as upload:
                self.assertEqual(run_request(request), 1)
                stage.assert_not_called()
                upload.assert_not_called()
            result = json.loads(request.with_name("result.json").read_text())
            self.assertFalse(result["ok"])
            self.assertIn("protocol mismatch", result["message"])

    def test_ftp_refuses_existing_directory(self):
        with tempfile.TemporaryDirectory() as temp:
            title=Path(temp)
            (title/"default.xbe").write_bytes(b"fixture")
            connection=MagicMock()
            connection.__enter__.return_value=connection
            with patch("deploy_xbox.ftplib.FTP", return_value=connection):
                with self.assertRaisesRegex(ValueError, "already exists"):
                    upload_new(title,"192.168.1.50",21,"xbox","test","/E/Games/Test")
            connection.mkd.assert_not_called()
            connection.storbinary.assert_not_called()

    def test_ftp_creates_missing_custom_parents(self):
        with tempfile.TemporaryDirectory() as temp:
            title=Path(temp)
            (title/"default.xbe").write_bytes(b"fixture")
            connection=MagicMock()
            connection.__enter__.return_value=connection
            directories={"/F"}
            files={}
            def cwd(path):
                if path not in directories:
                    raise ftplib.error_perm("550 missing")
            def mkdir(path):
                self.assertIn(path.rsplit("/",1)[0],directories)
                self.assertNotIn(path,directories)
                directories.add(path)
            connection.cwd.side_effect=cwd
            connection.mkd.side_effect=mkdir
            connection.storbinary.side_effect=lambda command, stream: files.__setitem__(command[5:],stream.read())
            connection.size.side_effect=lambda path: len(files[path])
            with patch("deploy_xbox.ftplib.FTP", return_value=connection):
                upload_new(title,"192.168.137.213",21,"xbox","test","/F/1test/Redux")
                self.assertEqual(files["/F/1test/Redux/default.xbe"],b"fixture")
                with self.assertRaisesRegex(ValueError,"already exists"):
                    upload_new(title,"192.168.137.213",21,"xbox","test","/F/1test/Redux")
            self.assertEqual(connection.storbinary.call_count,1)

    def test_incremental_plan_and_verified_transfer(self):
        with tempfile.TemporaryDirectory() as temp:
            previous, fresh = Path(temp)/"old", Path(temp)/"new"
            for root, code in ((previous,"old"), (fresh,"new")):
                (root/"media/showcase/Screen").mkdir(parents=True)
                (root/"default.xbe").write_bytes(b"same-runtime")
                (root/"media/showcase/Screen/main.as").write_text(code)
                for name in IDENTITY_FILES:
                    (root/name).write_text(("a" if root == previous else "b")*32)
            self.assertEqual([c[0] for c in plan_update(previous,fresh)],
                             ["media/showcase/Screen/main.as"])
            destination = "/F/1test/Redux"
            files = {destination+"/"+p.relative_to(previous).as_posix():p.read_bytes()
                     for p in previous.rglob("*") if p.is_file()}
            connection=MagicMock()
            connection.__enter__.return_value=connection
            connection.retrbinary.side_effect=lambda command, callback: callback(files[command[5:]])
            connection.storbinary.side_effect=lambda command, stream: files.__setitem__(command[5:],stream.read())
            def rename(source,target):
                assert target not in files
                files[target]=files.pop(source)
            connection.rename.side_effect=rename
            connection.delete.side_effect=lambda path: files.pop(path)
            with patch("deploy_xbox.ftplib.FTP", return_value=connection):
                self.assertEqual(upload_update(previous,fresh,"192.168.1.50",21,"xbox","test",destination),1)
            self.assertEqual(files[destination+"/media/showcase/Screen/main.as"],b"new")
            self.assertEqual(connection.storbinary.call_count,1)
            self.assertFalse(any(".bak" in p or ".tmp" in p for p in files))
            self.assertEqual((fresh/IDENTITY_FILES[0]).read_text(),"a"*32)
            (fresh/"default.xbe").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError,"Runtime"):
                plan_update(previous,fresh)
            (fresh/"default.xbe").write_bytes(b"same-runtime")
            (fresh/"media/showcase/Screen/new.as").write_text("added")
            with self.assertRaisesRegex(ValueError,"added/removed"):
                plan_update(previous,fresh)

if __name__ == "__main__":
    unittest.main()
