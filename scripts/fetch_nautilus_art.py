#!/usr/bin/env python3
"""旧命令兼容入口：不再执行下载。"""
from prepare_nautilus_art import main

if __name__ == "__main__":
    raise SystemExit(main())
