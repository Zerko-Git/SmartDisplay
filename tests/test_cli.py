import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class PinTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.env = dict(os.environ, HOME=tmp.name, XDG_RUNTIME_DIR=tmp.name, PATH=tmp.name + ":" + os.environ["PATH"])
        stub = Path(tmp.name) / "hyprctl"
        stub.write_text("""#!/bin/sh
case "$2" in
 monitors) echo '[{"name":"LEFT","x":-600,"y":0,"width":2000,"height":1200,"transform":1,"scale":2},{"name":"RIGHT","x":0,"y":0,"width":1600,"height":900,"transform":0,"scale":1}]';;
 cursorpos) echo "{\\"x\\":$X,\\"y\\":50}";;
esac
""")
        stub.chmod(0o755)

    def cli(self, *args, x=-1):
        return subprocess.check_output([Path(__file__).resolve().parents[1] / "smartdisplay", *args],
            env=dict(self.env, X=str(x)), text=True, stderr=subprocess.PIPE).strip()

    def test_select(self):
        self.assertEqual(self.cli("pin-status"), "auto")
        self.assertEqual(self.cli("pin"), "LEFT")
        self.assertEqual(self.cli("pin-status", x=1), "LEFT")
        self.assertEqual(self.cli("pin"), "auto")
        self.assertEqual(self.cli("pin", x=0), "RIGHT")
        self.assertEqual(self.cli("unpin"), "auto")
        self.assertEqual(self.cli("unpin"), "auto")

    def test_invalid(self):
        for args in [("pin", "LEFT"), ("unknown",), ("pin",)]:
            with self.assertRaises(subprocess.CalledProcessError):
                self.cli(*args, x=-601)
        self.assertEqual(self.cli("pin-status"), "auto")

    def test_effects(self):
        import json
        self.cli("_init")
        path = Path(self.cli("config"))
        settings = json.loads(path.read_text())
        settings["display"]["duration"] = 200
        settings["onStart"] = ["echo test"]
        path.write_text(json.dumps(settings))
        self.cli("_init")
        for mode in ("gaussian", "box", "motion", "radial"):
            self.cli("blur", "100", mode)
            self.cli("pixelate", "35")
            self.assertEqual(json.loads(path.read_text())["effects"],
                             dict(blur=100, pixelate=35, style=mode))
        self.cli("blur", "0")
        self.assertEqual(json.loads(path.read_text())["effects"]["pixelate"], 35)
        self.cli("clear")
        settings["effects"]["style"] = "radial"
        self.assertEqual(json.loads(path.read_text()), settings)
        for args in [("blur","101"), ("blur","-1"), ("blur","20","bad"), ("pixelate","x")]:
            with self.assertRaises(subprocess.CalledProcessError):
                self.cli(*args)
        self.assertEqual(json.loads(path.read_text()), settings)

    def test_examples_and_migration(self):
        import json
        self.cli("_init")
        path = Path(self.cli("config"))
        settings = json.loads(path.read_text())
        self.assertTrue(settings["onStart"])
        self.assertTrue(all(s.startswith("#") for s in settings["onStart"]))
        settings["display"]["quality"] = "balanced"
        settings["onStart"] = []
        path.write_text(json.dumps(settings))
        self.cli("_init")
        settings = json.loads(path.read_text())
        self.assertNotIn("quality", settings["display"])
        self.assertTrue(all(s.startswith("#") for s in settings["onStart"]))

    def test_terminal_return(self):
        import pty
        master, slave = pty.openpty()
        try:
            subprocess.run([Path(__file__).resolve().parents[1] / "smartdisplay", "blur", "0"],
                           env=self.env, stdout=slave, check=True)
            import select
            self.assertTrue(select.select([master], [], [], 1)[0])
            self.assertEqual(os.read(master, 32), b"\r")
            self.assertEqual(self.cli("blur", "0"), "")
        finally:
            os.close(slave)
            os.close(master)

    def test_audio_and_help(self):
        import json
        self.assertEqual(self.cli("-h"), self.cli("--help"))
        self.assertEqual(self.cli("help").count("Show this help"), 1)
        path = Path(self.cli("config"))
        for arg in ("off", "55", "on"):
            self.cli("audio", arg)
        self.assertEqual(json.loads(path.read_text())["audio"], {"enabled": True, "volume": 55})

    def test_display_migration(self):
        import json
        self.cli("_init")
        path = Path(self.cli("config"))
        self.assertNotIn("smart", path.read_text().lower())
        settings = json.loads(path.read_text())
        settings["display"] = {"smartSize": "1280x720", "smartEnabled": False,
                               "smartDuration": 200, "smartFps": 60, "fps": 30}
        settings["onStart"] = ["echo custom"]
        path.write_text(json.dumps(settings))
        self.cli("_init")
        self.cli("_init")
        result = json.loads(path.read_text())
        self.assertEqual(result["onStart"], settings["onStart"])
        self.assertEqual(result["display"]["fps"], 30)
        self.assertEqual(result["display"]["duration"], 200)
        self.assertEqual(result["display"]["size"], "1280x720")
        self.assertFalse(result["display"]["enabled"])
        self.assertNotIn("smart", path.read_text().lower())
