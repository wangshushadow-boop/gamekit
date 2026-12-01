"""从 WSL 启动本地站点并打开 Windows 默认浏览器。"""

import errno
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
from urllib.request import urlopen
from check_web_site import check_site

if not check_site():
    raise SystemExit(1)

site = Path(__file__).resolve().parents[1] / "build/web/site"
handler = partial(SimpleHTTPRequestHandler, directory=str(site))
url = "http://127.0.0.1:8081/nautilus/"
open_game = ["cmd.exe", "/c", "start", "", url]
try:
    server = ThreadingHTTPServer(("127.0.0.1", 8081), handler)
except OSError as error:
    if error.errno != errno.EADDRINUSE:
        raise
    # 重复双击时复用同一站点，保持浏览器存档所属的地址一致。
    page = (site / "nautilus/index.html").read_bytes()
    # 仅访问本机端口，确认已启动的站点；不请求外网。
    with urlopen(url, timeout=3) as response:
        if response.read(len(page) + 1) != page:
            raise RuntimeError("8081 端口已被其他站点占用") from error
    subprocess.run(open_game, check=True)
    raise SystemExit(0)

with server:
    print(f"Nautilus: {url}\nPress Ctrl+C to stop.", flush=True)
    subprocess.run(open_game, check=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
