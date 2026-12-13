"""Launch the real Godot and Chromium clients against one authority."""
import functools
import http.server
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

import lan_test


def main():
    lan_test.exe, data, lan_test.poses, engine, project, site, node_deps = sys.argv[1:]
    web = Path(__file__).resolve().parents[3] / "engines/threejs/nautilus/cross-client-test.cjs"
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=site)
    with lan_test.server(data) as (port, codes), tempfile.TemporaryDirectory() as work:
        env = dict(os.environ, LAN_PORT=str(port), LAN_OWNER=codes[0], LAN_GUEST=codes[1],
                   RTC_TEST_DONE=str(Path(work)/"done"), XDG_DATA_HOME=work)
        with http.server.ThreadingHTTPServer(("127.0.0.1",0), handler) as site_server:
            threading.Thread(target=site_server.serve_forever,daemon=True).start()
            gd = subprocess.Popen([engine,"--headless","--path",project,"--script","res://tests/cross_client_test.gd"],env=env)
            try:
                subprocess.run(["node",web,node_deps,f"http://127.0.0.1:{site_server.server_port}/nautilus/"],
                               env=env,check=True,timeout=55)
                if gd.wait(timeout=8):raise RuntimeError("Godot did not observe browser movement")
            finally:
                if gd.poll() is None:gd.kill()
                gd.wait()
                site_server.shutdown()


if __name__=="__main__":
    main()
