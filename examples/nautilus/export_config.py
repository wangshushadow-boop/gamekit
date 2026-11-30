"""构建时将 YAML 转为浏览器可直接读取的配置，避免在游戏循环中解析。"""
import json
from pathlib import Path
import sys

import yaml

config = yaml.safe_load(Path(sys.argv[1]).read_text(encoding="utf-8"))
Path(sys.argv[2]).write_text(json.dumps(config, allow_nan=False), encoding="utf-8")
