#!/usr/bin/env python3
"""只校验和复制本地 CC0 GLB；缺失时打印命令，不联网。"""
import argparse
import hashlib
import json
from pathlib import Path
import shlex
import shutil
import struct
import sys
from urllib.parse import quote

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "examples/nautilus/assets/catalog.json"
CACHE = ROOT / "build/art-cache"
DEFAULT_OUTPUT = ROOT / "build/web/site/nautilus/art"


def valid(path, item):
    try:
        if path.stat().st_size != item["size"] or item["size"] < 12:
            return False
        data = path.read_bytes()
    except OSError:
        return False
    digest = hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()
    return digest == item["blob_sha"] and struct.unpack_from("<4sII", data) == (b"glTF", 2, len(data))


def download_commands(items):
    # 仅生成命令文本，由使用者自行执行。URI 固定到已审核提交。
    commands = ["mkdir -p " + shlex.quote(str(CACHE))]
    for item in items:
        url = "https://raw.githubusercontent.com/" + item["repo"] + "/" + item["commit"] + "/" + quote(item["path"])
        target = CACHE / (item["blob_sha"] + ".glb")
        commands.append("curl -fL --retry 3 " + shlex.quote(url) + " -o " + shlex.quote(str(target)))
    return "\n".join(commands)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="只检查，不复制文件")
    mode.add_argument("--print-commands", action="store_true", help="只打印缺少资源的手动下载命令")
    args = parser.parse_args()
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    output = args.output.resolve()
    ready, missing = [], []
    for item in catalog["models"]:
        if item["license"] != "CC0-1.0":
            print("未授权的模型：" + item["id"], file=sys.stderr)
            return 1
        cached = CACHE / (item["blob_sha"] + ".glb")
        published = output / item["file"]
        source = next((p for p in (cached, published) if valid(p, item)), None)
        if source is None:
            missing.append(item)
        else:
            ready.append((source, published))
    if args.print_commands:
        if missing:
            print(download_commands(missing))
        return 0
    if missing:
        print("缺少或校验失败的美术资源：" + ", ".join(i["id"] for i in missing), file=sys.stderr)
        print("请自行执行以下命令后重试：\n" + download_commands(missing), file=sys.stderr)
        return 1
    if not args.check:
        output.mkdir(parents=True, exist_ok=True)
        for source, target in ready:
            if source.resolve() != target.resolve():
                shutil.copyfile(source, target)
        shutil.copyfile(CATALOG, output / "catalog.json")
        shutil.copyfile(CATALOG.with_name("README.md"), output / "CREDITS.md")
    print(f"本地美术资源校验通过：{len(ready)} 个 GLB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
