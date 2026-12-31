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

    def test_effects(self):
        self.cli("_init")
        path = Path(self.cli("config"))
        original = path.read_text() + "echo 'a=b; c'\n; echo disabled\n"
        path.write_text(original)
        state = Path(self.env["HOME"]) / ".local/state/smartdisplay/controls"
        for style in ("gaussian", "motion", "box", "radial"):
            self.cli("blur", "100", style)
            self.cli("pixelate", "35")
            self.assertIn("style = " + style, state.read_text())
            self.assertIn("blur = 100", state.read_text())
        self.cli("blur", "0")
        self.assertIn("pixelate = 35", state.read_text())
        self.cli("clear")
        for args in [("blur","101"), ("blur","-1"), ("blur","20","bad"), ("pixelate","x")]:
            with self.assertRaises(subprocess.CalledProcessError):
                self.cli(*args)
        self.assertEqual(path.read_text(), original)

    def test_audio_and_help(self):
        self.assertEqual(self.cli("-h"), self.cli("--help"))
        self.assertEqual(self.cli("help").count("Show this help"), 1)
        path = Path(self.cli("config"))
        path = Path(self.env["HOME"]) / ".local/state/smartdisplay/controls"
        for arg in ("off", "55", "on"):
            self.cli("audio", arg)
        self.assertIn("enabled = 1", path.read_text())
        self.assertIn("volume = 55", path.read_text())

    def test_migration(self):
        import json
        path = Path(self.cli("config"))
        path.parent.mkdir(parents=True)
        old = {"display":{"crop":True,"duration":200,"fps":30},
               "audio":{"delayMs":80},"onStart":["echo hello", "# disabled"]}
        path.with_suffix(".json").write_text(json.dumps(old))
        self.cli("_init")
        self.cli("_init")
        for line in ["animate = true","duration = 200","fps = 30",
                     "exec = echo hello","; # disabled"]:
            self.assertIn(line, path.read_text().splitlines())
        self.assertNotIn("crop", path.read_text())
        self.assertEqual(json.loads(path.with_suffix(".json").read_text()), old)
