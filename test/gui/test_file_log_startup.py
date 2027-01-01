"""Launch the actual GUI entry point with isolated directory anchors and sentinel logs.

The startup diagnostic proves file logging was configured even on a headless host;
no window or display is required. Each child is terminated after that observation.
File enable/disable behavior and rendered controls have separate composition/GUI tests.
"""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest


_BINARY = None


def _find_binary():
    if _BINARY is not None:
        return Path(_BINARY).resolve()
    root = Path(__file__).resolve().parents[2]
    for base in (root / "build/Release/static/bin", root / "build/Release/shared/bin"):
        for relative in ("LumiceGUI", "LumiceGUI.exe", "LumiceGUI.app/Contents/MacOS/LumiceGUI"):
            candidate = base / relative
            if candidate.is_file():
                return candidate
    return None


class GuiFileLogStartup(unittest.TestCase):
    def test_startup_does_not_create_or_truncate_logs(self):
        binary = _find_binary()
        if binary is None:
            self.skipTest("LumiceGUI product binary is not built")
        for mode in ("normal", "explicit", "disabled", "blocked-explicit"):
            for existing in (False, True):
                with self.subTest(mode=mode, existing=existing), tempfile.TemporaryDirectory() as tmp:
                    root = Path(tmp)
                    home = root / "home"
                    profile = root / "profile"
                    home.mkdir()
                    profile.mkdir()
                    # Seed all OS candidates, independently of the resolver under test.
                    personal_dirs = [home / "Library/Application Support/Lumice", home / "Lumice", home / "lumice"]
                    log_paths = [directory / "lumice.log" for directory in personal_dirs + [profile, root]]
                    for path in log_paths:
                        path.parent.mkdir(parents=True, exist_ok=True)
                        if existing:
                            path.write_bytes(b"PREVIOUS SESSION SENTINEL\n")
                    before = {path: path.read_bytes() if path.exists() else None for path in log_paths}
                    env = dict(os.environ, HOME=str(home), APPDATA=str(home), XDG_CONFIG_HOME=str(home))
                    blocked = root / "blocked"
                    blocked.write_text("unwritable directory sentinel")
                    args = {"normal": [], "explicit": ["--user-config", str(profile)],
                            "disabled": ["--no-user-config"],
                            "blocked-explicit": ["--user-config", str(blocked)]}[mode]
                    command = [str(binary), "--skip-calibration", "-v", *args]
                    stderr_path = root / "stderr.txt"
                    with stderr_path.open("wb") as stream:
                        child = subprocess.Popen(command, cwd=root, env=env, stdout=stream, stderr=stream)
                        try:
                            deadline = time.monotonic() + 15
                            while time.monotonic() < deadline:
                                output = stderr_path.read_text(errors="replace")
                                changed = any((path.read_bytes() if path.exists() else None) != contents
                                              for path, contents in before.items())
                                if "[GUI] File logging: disabled; destination " in output or child.poll() is not None or changed:
                                    break
                                time.sleep(0.02)
                        finally:
                            if child.poll() is None:
                                child.terminate()
                            code = child.wait(timeout=15)
                    after = {path: path.read_bytes() if path.exists() else None for path in log_paths}
                    self.assertEqual(before, after)
                    self.assertEqual(blocked.read_text(), "unwritable directory sentinel")
                    self.assertIn("[GUI] File logging: disabled; destination ", output, output)
                    if mode == "explicit":
                        self.assertIn(str(profile / "lumice.log"), output)
                    elif mode == "blocked-explicit":
                        self.assertIn(str(blocked / "lumice.log"), output)
                    elif mode == "disabled":
                        self.assertIn("isolated temporary directory on enable", output)
                    else:
                        self.assertTrue(any(str(path) in output for path in log_paths[:3]), output)
                    print(json.dumps({"command": command, "mode": mode, "existing": existing,
                                      "child_exit": code, "logs_unchanged": True}))


if __name__ == "__main__":
    _BINARY = sys.argv[1]
    unittest.main(argv=[sys.argv[0]])
