"""用临时进程验证开发入口和普通托管的隔离，不访问用户存档。"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import launch_nautilus as launch


@unittest.skipUnless(sys.platform.startswith("linux"), "托管脚本需要 Linux 或 WSL")
class LaunchTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.scripts = self.root / "scripts/linux"
        self.scripts.mkdir(parents=True)
        self.build = self.root / "build/godot-linux"
        self.build.mkdir(parents=True)

    def executable(self, path, body):
        path.write_text("#!/bin/bash\nset -eu\n" + body)
        path.chmod(0o755)

    def test_host_mode(self):
        script = "run_nautilus_local.sh"
        shutil.copy(launch.ROOT / "scripts/linux" / script, self.scripts)
        (self.build / "lan-poses.txt").touch()
        server = self.root / "build/server/games/nautilus"
        server.mkdir(parents=True)
        (self.root / "build/server/CMakeCache.txt").touch()
        self.executable(self.root / "cmake", "exit 0\n")
        self.executable(server / "nautilus_server", """
echo "${NAUTILUS_DEV:-play} $3 $1 $5"
exec sleep 10
""")
        env = dict(os.environ, PATH=f"{self.root}:{os.environ['PATH']}", NAUTILUS_DEV="1")
        for mode, expected in (("--play", "play 0.0.0.0"), ("--dev", "1 127.0.0.1")):
            with self.subTest(mode=mode), subprocess.Popen(
                ["bash", self.scripts / script, "linux", "save path", "data path", mode],
                env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            ) as host:
                self.assertEqual(host.stdout.readline().strip(), expected + " data path save path")
                host.stdin.close()
                self.assertEqual(host.wait(timeout=3), 0)

    def test_editor_lifetime(self):
        self.executable(self.build / "godot", """
test "$NAUTILUS_DEV" = 1
test "$GAMEKIT_PROJECT_ROOT" = "$PWD"
echo '["save path", "data path"]' > "$NAUTILUS_READY_FILE"
for i in {1..30}; do test -f started && exit 0; sleep .1; done
exit 1
""")
        self.executable(self.scripts / "run_nautilus_config.sh", """
test "$1" = --managed && test "$2" = "save path" && test "$3" = "data path" || exit 1
touch started
read -r || touch stopped
""")
        with patch.object(launch, "ROOT", self.root), patch.object(launch, "BUILD", self.build), \
             patch.dict(os.environ, GODOT=str(self.build / "godot")):
            self.assertEqual(launch.main(self.build / "ready.json"), 0)
        self.assertTrue((self.root / "stopped").is_file())


if __name__ == "__main__":
    unittest.main()
