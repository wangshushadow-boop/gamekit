#!/usr/bin/env python3
"""按固定 Git blob 校验下载 CC0 模型；只发布清单中的资源。"""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
import shutil
import struct
import urllib.request
from urllib.parse import quote

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "examples/nautilus/assets/catalog.json"

def valid(data, item):
    # Git blob hash 包含对象头；固定提交、大小及内容三重检查。
    if len(data) != item["size"] or len(data) < 12:
        return False
    digest = hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()
    return digest == item["blob_sha"] and struct.unpack_from("<4sII", data) == (b"glTF", 2, len(data))

def fetch(item, output, cache):
    if item["license"] != "CC0-1.0":
        raise ValueError("未授权的模型: " + item["id"])
    cached = cache / (item["blob_sha"] + ".glb")
    if not cached.exists() or not valid(cached.read_bytes(), item):
        url = "https://raw.githubusercontent.com/" + item["repo"] + "/" + item["commit"] + "/" + quote(item["path"])
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Nautilus-Art/1"}), timeout=60) as response:
            data = response.read(item["size"] + 1)
        if not valid(data, item):
            raise ValueError("模型校验失败: " + item["id"])
        tmp = cached.with_suffix(".tmp")
        tmp.write_bytes(data)
        tmp.replace(cached)
    shutil.copyfile(cached, output / item["file"])
    print("CC0 GLB OK:", item["id"], item["size"], flush=True)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    output = args.output
    cache = ROOT / "build/art-cache"
    cache.mkdir(parents=True, exist_ok=True)
    output.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(lambda item: fetch(item, output, cache), catalog["models"]))
    # 只有全部文件校验成功才写入发布清单。
    shutil.copyfile(CATALOG, output / "catalog.json")
    shutil.copyfile(CATALOG.with_name("README.md"), output / "CREDITS.md")
    print("Art verified:", len(catalog["models"]), "models")

if __name__ == "__main__":
    main()
