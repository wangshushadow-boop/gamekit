#!/usr/bin/env python3
"""校验统一资源库，按游戏引用发布本地模型；绝不联网。"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shlex
import shutil
import struct
import sys
from urllib.parse import quote
from merge_animations import merge_animations
from retarget_animations import retarget_kaykit, with_axe_chop

ROOT = Path(__file__).resolve().parents[1]
ASSET_ROOT = ROOT / "assets"
CATALOG = ASSET_ROOT / "catalog.yaml"
PRESENTATION = ROOT / "games/nautilus/config/presentation.yaml"
CACHE = ROOT / "build/art-cache"
DEFAULT_OUTPUT = ROOT / "build/web/site/nautilus/art"


def read_manifest(path):
    # 仅支持 JSON 兼容的 YAML 流式语法和整行注释，不实现通用 YAML 解析器。
    def unique(pairs):
        out = {}
        for key, value in pairs:
            if key in out:
                raise ValueError("重复字段：" + key)
            out[key] = value
        return out
    data = "\n".join(line for line in path.read_text(encoding="utf-8").splitlines()
                     if not line.lstrip().startswith("#"))
    return json.loads(data, object_pairs_hook=unique)


def validate_equipment(rows):
    def finite(value):
        return type(value) in (int, float) and math.isfinite(value)

    def triple(values):
        return isinstance(values, list) and len(values) == 3 and all(map(finite, values))

    anchors = {"main_hand", "off_hand", "head", "chest", "leg_l", "leg_r", "foot_l", "foot_r"}
    if not isinstance(rows, list) or not rows:
        raise ValueError("缺少装备外观")
    for row in rows:
        if (not isinstance(row, dict) or set(row) - {"role"} != {"visual", "anchor", "parts"}
                or not isinstance(row["visual"], str) or not row["visual"] or row["anchor"] not in anchors
                or not isinstance(row["parts"], list) or not row["parts"]):
            raise ValueError("非法装备外观或挂点")
        for part in row["parts"]:
            if (not isinstance(part, dict) or set(part) - {"role"} != {"size_m", "position_m", "rotation_z_rad", "color"}
                    or not triple(part["size_m"]) or min(part["size_m"]) <= 0 or not triple(part["position_m"])
                    or not finite(part["rotation_z_rad"]) or not re.fullmatch("#[0-9a-fA-F]{6}", part["color"])):
                raise ValueError("非法装备部件：" + row["visual"])


def resolve_models(catalog, presentation):
    if (set(presentation) != {"schema_version", "assets", "equipment", "buildings"} or catalog["schema_version"] != 1
            or type(presentation["schema_version"]) is not int or presentation["schema_version"] != 1):
        raise ValueError("不支持的资源配置版本")
    assets = presentation["assets"]
    if (set(assets) != {"scene_assets", "bindings"} or not isinstance(assets["scene_assets"], dict)
            or not isinstance(assets["bindings"], dict)):
        raise ValueError("缺少或非法的场景资源或模型绑定")
    validate_equipment(presentation["equipment"])
    buildings = presentation["buildings"]
    if not isinstance(buildings, dict) or not buildings:
        raise ValueError("缺少建筑外观")
    for key, visual in buildings.items():
        if (not re.fullmatch("[1-9][0-9]{0,9}", key) or int(key) > 2147483647
                or visual not in ("bench", "cabin", "warehouse", "farmland", "furnace")):
            raise ValueError("建筑编号或外观预设无效：" + key)
    by_id, filenames, paths = {}, set(), set()
    for model in catalog["models"]:
        asset_id = model["id"]
        source = Path(model["source_path"])
        filename = model["file"]
        if (not isinstance(asset_id, str) or not asset_id or asset_id in by_id
                or source.is_absolute() or ".." in source.parts or source.suffix != ".glb"
                or len(source.parts) < 2 or source.parts[0] != model["category"]
                or source in paths or Path(filename).name != filename
                or not filename.endswith(".glb") or filename in filenames):
            raise ValueError("重复或非法资源：" + str(asset_id))
        if not isinstance(model["size"], int) or model["size"] < 12:
            raise ValueError("非法模型大小：" + asset_id)
        if len(model["blob_sha"]) != 40 or any(c not in "0123456789abcdef" for c in model["blob_sha"]):
            raise ValueError("非法模型哈希：" + asset_id)
        by_id[asset_id] = model
        filenames.add(filename)
        paths.add(source)
    models = []
    for role, binding in assets["bindings"].items():
        required = {"asset_id", "height_m", "rotation_rad"}
        if not role or not required <= set(binding) or set(binding) - required - {"rig", "animations"}:
            raise ValueError("非法表现绑定：" + role)
        asset_id = binding["asset_id"]
        if asset_id not in by_id:
            raise ValueError("未知资源 ID：" + str(asset_id))
        model = by_id[asset_id]
        if model["license"] != "CC0-1.0":
            raise ValueError("未授权的模型：" + asset_id)
        height, rotation = binding["height_m"], binding["rotation_rad"]
        if not all(type(v) in (int, float) and math.isfinite(v) for v in (height, rotation)) or height <= 0:
            raise ValueError("非法表现尺寸或方向：" + role)
        row = dict(model, id=role, asset_id=asset_id, height=height, rotation=rotation)
        if "rig" in binding:
            rig = binding["rig"]
            keys = {"root_bone", "main_hand", "hand_slots", "hidden_nodes", "grip_offset_m", "grip_quaternion"}
            if not isinstance(rig, dict) or set(rig) != keys:
                raise ValueError("非法骨骼配置：" + role)
            if any(not isinstance(rig[k], str) or not rig[k] for k in ("root_bone", "main_hand")):
                raise ValueError("非法骨骼名称：" + role)
            for key in ("hand_slots", "hidden_nodes"):
                names = rig[key]
                if not isinstance(names, list) or any(not isinstance(n, str) or not n for n in names) or len(set(names)) != len(names):
                    raise ValueError("非法骨骼或隐藏节点列表：" + role)
            if rig["main_hand"] not in rig["hand_slots"]:
                raise ValueError("主手必须属于手部挂点：" + role)
            for key, count in (("grip_offset_m", 3), ("grip_quaternion", 4)):
                values = rig[key]
                if not isinstance(values, list) or len(values) != count or any(type(v) not in (int, float) or not math.isfinite(v) for v in values):
                    raise ValueError("非法握持变换：" + role)
            if not any(rig["grip_quaternion"]):
                raise ValueError("握柄四元数不能全为零：" + role)
            row["rig"] = rig
        if "animations" in binding:
            clips = binding["animations"]
            if "rig" not in binding or not isinstance(clips, dict) or not clips:
                raise ValueError("动作库必须绑定有骨骼的角色：" + role)
            row["animation_sources"] = []
            names = set()
            for aid, spec in clips.items():
                if not isinstance(spec, dict) or set(spec) != {"clips", "retarget"} or spec["retarget"] not in ("same_rig", "kaykit_medium_to_ual"):
                    raise ValueError("非法动画重定向定义：" + str(aid))
                wanted = spec["clips"]
                source = by_id.get(aid)
                if (not source or source["category"] != "animations" or source["license"] != "CC0-1.0"
                        or not isinstance(wanted, list) or not wanted or any(not isinstance(n, str) or not n for n in wanted)
                        or len(set(wanted)) != len(wanted) or names.intersection(wanted)):
                    raise ValueError("非法动画资源：" + str(aid))
                names.update(wanted)
                # 独立动画也使用统一的资源 ID，供缺失资源诊断使用。
                row["animation_sources"].append(dict(source, asset_id=aid, clips=wanted, retarget=spec["retarget"]))
        models.append(row)
    if not models:
        raise ValueError("没有游戏资源引用")
    return models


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
    # 仅返回命令文本。固定源文件提交，目标为统一资源库而非具体游戏。
    commands, seen = [], set()
    for item in items:
        target = ASSET_ROOT / item["source_path"]
        if target in seen:
            continue
        seen.add(target)
        if "archive_member" in item:
            # 官方 Standard 包是 ZIP；这里只打印手动命令，构建不会联网。
            archive = CACHE / (target.stem + ".zip")
            endpoint = f'{item["source"]}/file/{item["itch_upload_id"]}?source=game_download&as_props=1'
            commands.append("mkdir -p " + shlex.quote(str(CACHE)) + " " + shlex.quote(str(target.parent)))
            resolve_url = shlex.quote("import json,sys; print(json.load(sys.stdin)['url'])")
            commands.append(f'curl -fsSL -X POST {shlex.quote(endpoint)} | python3 -c {resolve_url} | '
                            f'xargs -I URL curl -fL --retry 3 -o {shlex.quote(str(archive))} URL')
            extract = ("import sys,zipfile,pathlib; "
                       "pathlib.Path(sys.argv[3]).write_bytes(zipfile.ZipFile(sys.argv[1]).read(sys.argv[2]))")
            commands.append("python3 -c " + shlex.join([extract, str(archive), item["archive_member"], str(target)]))
            continue
        url = "https://raw.githubusercontent.com/" + item["repo"] + "/" + item["commit"] + "/" + quote(item["path"])
        commands.append("mkdir -p " + shlex.quote(str(target.parent)))
        commands.append("curl -fL --retry 3 " + shlex.quote(url) + " -o " + shlex.quote(str(target)))
    return "\n".join(commands)


def source_models(models):
    """列出实际引用的原始资源，同样执行固定哈希验证。"""
    seen = set()
    for model in models:
        for item in [model, *model.get("animation_sources", [])]:
            if item["source_path"] not in seen:
                seen.add(item["source_path"])
                yield item


def prepared_name(model):
    return Path(model["file"]).stem + "-animated.glb"


def prepared_bytes(model, output):
    base = (output / model["file"]).read_bytes()
    for a in model["animation_sources"]:
        donor = (output / a["file"]).read_bytes()
        if a["retarget"] == "same_rig":
            if a["asset_id"] == "animations.quaternius_ual2" and "Axe_Chop" in a["clips"]:
                donor = with_axe_chop(donor)
            base = merge_animations(base, [(donor, a["clips"])])
        else:
            base = retarget_kaykit(base, donor, a["clips"])
    return base


def runtime_manifest(models):
    rows = []
    for model in models:
        row = dict(model)
        if row.get("animation_sources"):
            row["source_file"] = row["file"]
            row["file"] = prepared_name(row)
        rows.append(row)
    return {"schema_version": 1, "models": rows}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--presentation", type=Path, default=PRESENTATION)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--scene-assets", action="store_true", help="同时准备客户端使用的地表贴图与多文件 glTF")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="只检查，不复制文件")
    mode.add_argument("--print-commands", action="store_true", help="只打印缺少资源的手动下载命令")
    args = parser.parse_args()
    try:
        catalog, presentation = read_manifest(CATALOG), read_manifest(args.presentation)
        models = resolve_models(catalog, presentation)
        output = args.output.resolve()
        if args.scene_assets:
            assets = catalog["scene_assets"]
            scene_files = []
            commands = []
            for role, asset_id in presentation["assets"]["scene_assets"].items():
                asset = assets[asset_id]
                if asset["license"] != "CC0-1.0":
                    raise ValueError("未授权的场景资源：" + asset_id)
                for entry in asset["files"]:
                    src = ASSET_ROOT / asset["directory"] / entry["file"]
                    dst = output / role / entry["file"]
                    if not src.resolve().is_relative_to(ASSET_ROOT) or not dst.resolve().is_relative_to(output):
                        raise ValueError("非法场景资源路径：" + entry["file"])
                    if not src.is_file() or hashlib.md5(src.read_bytes()).hexdigest() != entry["md5"]:
                        if "url" in entry:
                            commands.append("mkdir -p " + shlex.quote(str(src.parent)) + " && " +
                                            shlex.join(["curl", "-fL", entry["url"], "-o", str(src)]))
                        else:
                            commands.append(shlex.join(["git", "restore", "--", src.relative_to(ROOT).as_posix()]))
                    scene_files.append((src, dst))
            if commands:
                print("# 请手动准备场景资源：\n" + "\n".join(commands))
                if not args.print_commands:
                    return 1
            if not args.print_commands and not args.check:
                for src, dst in scene_files:
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(src, dst)
        ready, missing = [], []
        for item in source_models(models):
            canonical = ASSET_ROOT / item["source_path"]
            cached = CACHE / (item["blob_sha"] + ".glb")
            published = output / item["file"]
            # 优先使用根资源库；兼容旧哈希缓存与已发布模型。
            source = next((p for p in (canonical, cached, published) if valid(p, item)), None)
            if source is None:
                missing.append(item)
            else:
                ready.append((source, canonical, published))
        if args.print_commands:
            if missing:
                print(download_commands(missing))
            return 0
        if missing:
            print("缺少或校验失败的美术资源：" + ", ".join(i["asset_id"] for i in missing), file=sys.stderr)
            print("请自行执行以下命令后重试：\n" + download_commands(missing), file=sys.stderr)
            return 1
        if not args.check:
            # 全部资源校验通过后才进行本地迁移和发布。
            output.mkdir(parents=True, exist_ok=True)
            for source, canonical, target in ready:
                canonical.parent.mkdir(parents=True, exist_ok=True)
                if source.resolve() != canonical.resolve():
                    shutil.copyfile(source, canonical)
                if canonical.resolve() != target.resolve():
                    shutil.copyfile(canonical, target)
            for model in models:
                if model.get("animation_sources"):
                    (output / prepared_name(model)).write_bytes(prepared_bytes(model, output))
            (output / "catalog.json").write_text(json.dumps(runtime_manifest(models), ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
            shutil.copyfile(CATALOG.with_name("README.md"), output / "CREDITS.md")
        print(f"本地美术资源校验通过：{len(models)} 个绑定")
        return 0
    except (OSError, ValueError, KeyError, TypeError, IndexError, struct.error) as error:
        print("资源配置错误：" + str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
