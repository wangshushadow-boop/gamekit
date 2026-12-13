"""读取配置的原始字段、注释和模板来源。业务校验仍由客户端及 C++ 装配层负责。"""
import json
import math
import re
from functools import cache
from pathlib import PurePosixPath

import yaml

from catalog import CLIENTS, describe, timing
from yaml_edit import edit_source


def parse_client(source):
    def unique(pairs):
        result = dict(pairs)
        if len(result) != len(pairs):
            raise ValueError("客户端配置含重复键")
        return result

    raw = "\n".join(line for line in source.splitlines() if not line.lstrip().startswith("#"))
    data = json.loads(raw, object_pairs_hook=unique)
    json.dumps(data, allow_nan=False)
    if not isinstance(data, dict):
        raise ValueError("客户端配置根节点必须是对象")
    return data


class Loader(yaml.BaseLoader):
    depth = 0

    def compose_node(self, parent, index):
        event = self.peek_event()
        if event.anchor or event.tag:
            raise ValueError("不支持 YAML 锚点、别名或显式类型")
        self.depth += 1
        if self.depth > 48:
            raise ValueError("配置嵌套层级过深")
        node = super().compose_node(parent, index)
        self.depth -= 1
        return node


def scalar(node):
    # BaseLoader 保留原文，避免把 on、yes、日期、带前导零的编号按 YAML 1.1 转型。
    value = node.value
    if node.style:
        return value
    lower = value.lower()
    if lower in ("", "null", "~"):
        return None
    if lower in ("true", "false"):
        return lower == "true"
    if re.fullmatch(r"[+-]?(0|[1-9][0-9]*)", value):
        return int(value)
    if any(ch in value for ch in ".eE") and re.fullmatch(
            r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?", value):
        number = float(value)
        if math.isfinite(number):
            return number
        raise ValueError("配置数值必须有限")
    if lower.lstrip("+-") in (".nan", ".inf", "nan", "inf", "infinity"):
        raise ValueError("配置数值必须有限")
    return value


def read_document(key, source):
    if len(source.encode()) > 96 * 1024:
        raise ValueError("文档不能超过 96 KiB")
    try:
        root = yaml.compose(source, Loader)
    except yaml.YAMLError as error:
        raise ValueError(str(error)) from error
    if not isinstance(root, yaml.MappingNode):
        raise ValueError("配置根节点必须是映射")
    lines = source.splitlines()
    notes = {}
    for line in lines:
        match = re.fullmatch(r"\s*#\s*([\w.*\[\]-]+)｜([^｜]+)｜(.+)", line)
        if match:
            notes[match[1]] = match[2], match[3]
    labels = {}

    def comment(path, field, node):
        parts = path.split(".")
        candidates = [path, ".".join(parts[-2:])]
        if len(parts) >= 3:
            candidates.append(f"{parts[-3]}.*.{parts[-1]}")
        candidates.append(re.sub(r"\[\d+\]$", "", parts[-1]))
        for name in candidates:
            if name in notes:
                return notes[name]
        # 从值的结束位置找注释，避开字符串内部的 # 和同一行中别的字段。
        end = node.end_mark
        tail = lines[end.line][end.column:].strip() if end.line < len(lines) else ""
        if field and node.start_mark.line > field.start_mark.line:
            tail = lines[field.start_mark.line][field.end_mark.column:].lstrip(": \t")
        if not tail.startswith("#") and field and field.start_mark.line:
            previous = lines[field.start_mark.line - 1].strip()
            if previous.startswith("#") and previous.count("｜") < 2:
                tail = previous
        if tail.startswith("#"):
            text = tail[1:].strip()
            label, _, detail = text.partition("｜")
            return label, detail or text
        if not field and "[" in path:
            return labels.get(path.rsplit("[", 1)[0], (parts[-1], ""))
        return parts[-1], ""

    def read(node, path="", field=None):
        if path:
            if len(path) > 512:
                raise ValueError("字段路径过长")
            if path in labels:
                raise ValueError(f"重复或歧义字段 {path}")
            labels[path] = comment(path, field, node)
        if isinstance(node, yaml.MappingNode):
            value = {}
            for name, item in node.value:
                if not isinstance(name, yaml.ScalarNode) or not re.fullmatch(r"[\w.-]+", name.value):
                    raise ValueError("字段名必须是简单标识")
                if "." in name.value and key not in CLIENTS:
                    raise ValueError("字段名不能含点号")
                child = f"{path}.{name.value}" if path else name.value
                value[name.value] = read(item, child, name)
            return value
        if isinstance(node, yaml.SequenceNode):
            return [read(item, f"{path}[{i}]") for i, item in enumerate(node.value)]
        return scalar(node)

    data = read(root)
    if key in CLIENTS:
        data = parse_client(source)
    if key.startswith("config/definitions/"):
        if not isinstance(data.get("definitions"), list):
            raise ValueError("definitions 必须是数组")
        for row in data["definitions"]:
            if not isinstance(row, dict):
                raise ValueError("对象定义必须是映射")
            for name in ("id", "extends"):
                if name == "extends" and name not in row:
                    continue
                if type(row.get(name)) not in (str, int) or not re.fullmatch(r"[a-zA-Z0-9_.-]{1,128}", str(row[name])):
                    raise ValueError(f"对象 {name} 必须是非空标识或数字")
            if not isinstance(row.get("abstract", False), bool):
                raise ValueError("abstract 必须是布尔值")
    return data, labels


REFERENCES = {
    "definition_id": "actors", "player_definition_id": "actors",
    "behavior_id": "profiles", "innate_ability_id": "innate", "loot_id": "loot",
    "home_type_id": "types", "terrain": "terrain", "climate": "climates",
    "ecosystem": "ecosystems", "spawns": "spawns", "kit_recipe": "recipes", "recipe": "recipes",
    "moveset": "movesets", "next_action": "actions", "primary": "actions", "heavy": "actions",
    "item": "inventory", "item_definition_id": "inventory", "healing_item": "inventory",
    "gear": "gear", "spares": "gear", "starter_main_hand": "gear", "construction_tool": "gear",
}
ENUMS = {
    "algorithm": ["tactical", "forage", "pursuit", "idle"],
    "role": ["player", "animal", "monster", "npc", "boss"],
    "appearance": ["human", "rabbit", "beast"], "discovery": ["none", "rabbit", "beast"],
    "discoveries": ["berry", "wood", "stone", "rabbit", "beast", "water", "mountain"],
    "faction": ["settlers", "wildlife", "raiders", "neutral"], "tree": ["broadleaf", "pine", "dry"],
    "type": ["sunny", "rain", "fog", "sand", "snow", "storm"], "style": [1, 2, 3, 4],
    "slot": ["main_hand", "off_hand", "head", "chest", "legs", "feet", "ring"],
    "attribute": ["max_health", "max_stamina", "attack", "defense", "movement_speed_mps"],
    "operation": ["add", "multiply"], "group": ["body", "equipment", "none"],
    "hit_type": ["sweep", "projectile"], "ability": ["none", "attack", "aim", "guard"],
    "socket": ["weapon", "shield", "projectile", "body"],
    "cancel_actions": ["dodge", "guard", "move", "jump"],
    "on_disconnect": ["despawn", "keep", "ai"], "control_access": ["owned", "any"],
    "targeting": ["weighted", "nearest", "highest_threat"],
    "defense_rule": ["attack_minus_defense", "armor_ratio"],
    "mitigation": ["armor", "resistance", "block"], "stages": ["hit", "scale", "critical"],
}
TAGS = ["alive", "grounded", "airborne", "stable", "staggered", "guard_input", "crouch_input",
        "attacking", "evading", "moving", "sprinting", "guard_pose", "crouch_pose", "jump_held",
        "dead", "charging", "switching", "armed", "guard_capable", "projectile_capable",
        "invulnerable", "super_armor", "poise_boosted", "movement_restricted"]


def collection(key):
    if key.startswith("config/definitions/"):
        return "actors" if "/actors/" in key else PurePosixPath(key).stem
    return None


def document_fields(key, source, current):
    data, labels = read_document(key, source)
    group = collection(key)
    fields = []
    # 共享父模板和候选列表可能被多次展开，限制预览的总量。
    remaining = 4 * 1024 * 1024

    @cache
    def definitions(name):
        # 只访问所引用的集合。复制数组项后允许暂时重名，按第一条解析，提交仍由业务层严格校验。
        result = {}
        for file, text in {**current, key: source}.items():
            if collection(file) != name:
                continue
            rows, info = (data, labels) if file == key else read_document(file, text)
            for i, row in enumerate(rows["definitions"]):
                result.setdefault(str(row["id"]), (row, info, f"definitions[{i}]"))
        return result

    def parents(row, name):
        result = []
        seen = {str(row["id"])}
        while "extends" in row:
            parent = str(row["extends"])
            if parent in seen or len(result) >= 32:
                raise ValueError(f"模板循环继承或层级过深 {parent}")
            if parent not in definitions(name):
                raise ValueError(f"找不到父模板 {parent}")
            seen.add(parent)
            row, info, prefix = definitions(name)[parent]
            result.append((row, info, prefix, row["id"]))
        return result

    def options(path, row):
        name = re.sub(r"\[\d+\]$", "", path.split(".")[-1])
        if key in CLIENTS:
            if path.startswith("buildings."):
                return ["bench", "cabin", "warehouse", "farmland", "furnace"]
            return None
        if name in ("required_tags", "blocked_tags", "granted_tags"):
            return ["invulnerable", "super_armor"] if group == "actions" and name == "granted_tags" else TAGS
        if name == "extends" and row:
            return [obj["id"] for obj, _, _ in definitions(group).values() if obj["id"] != row["id"]]
        if name == "hit_type" and group == "innate":
            return ["contact_charge"]
        target = REFERENCES.get(name)
        if path.startswith("inventory.roles.") or path.startswith("inventory.defaults.starter_items[") and name == "id":
            target = "inventory"
        if name == "id" and group in ("gear", "weapons"):
            target = "inventory" if group == "gear" else "gear"
        if not target:
            return ENUMS.get(name)
        choices = []
        if name in ("next_action", "heavy", "innate_ability_id"):
            choices.append("")
        if group == "weapons" and name == "id":
            choices.append("unarmed")
        for obj, _, _ in definitions(target).values():
            if obj.get("abstract"):
                continue
            if target == "actors":
                role = obj.get("role") or next((p["role"] for p, *_ in parents(obj, target) if "role" in p), None)
                if (name == "player_definition_id") != (role == "player"):
                    continue
            if name != "next_action" or not row or row["id"] != obj["id"]:
                choices.append(obj["id"])
        return choices

    def walk(path, layers, row=None):
        nonlocal remaining
        # 每层保留原文中的路径、注释和定义 ID。映射递归叠加，数组和标量整体取最近的一层。
        value, info, origin, owner = layers[0]
        if isinstance(value, dict):
            children = {}
            for obj, notes, prefix, template in layers:
                if not isinstance(obj, dict):
                    break
                for name, child in obj.items():
                    if template is not None and "." not in prefix and name in ("abstract", "extends", "id"):
                        continue
                    child_origin = f"{prefix}.{name}" if prefix else name
                    children.setdefault(name, []).append((child, notes, child_origin, template))
            for name, entries in children.items():
                walk(f"{path}.{name}" if path else name, entries, row)
            return
        if owner is not None and isinstance(value, list):
            return
        label, comment = info[origin]
        kind = {str: "string", bool: "boolean", int: "number", float: "number",
                list: "array", type(None): "null"}[type(value)]
        field = dict(path=path, label=label, comment=comment, type=kind, value=value, timing=timing(key, path))
        if owner is not None:
            field["inherited"] = owner
        elif len(layers) > 1:
            field["overridden"] = layers[1][3]
        if type(value) in (str, int) and (choices := options(path, row)):
            field["options"] = choices
        remaining -= len(json.dumps(field, ensure_ascii=False))
        if remaining < 0:
            raise ValueError("展开后的字段预览过大")
        fields.append(field)
        if isinstance(value, list):
            for i, item in enumerate(value):
                child = f"{path}[{i}]"
                entries = [(item, info, child, None)]
                if path == "definitions" and group:
                    entries.extend(parents(item, group))
                    walk(child, entries, item)
                else:
                    walk(child, entries, row)

    walk("", [(data, labels, "", None)])
    return fields


def inspect_document(key: str, source: str, baseline: str, current: dict[str, str], edit: dict | None):
    fields = document_fields(key, source, current)
    if edit is not None:
        if not isinstance(edit, dict):
            raise ValueError("字段编辑必须是对象")
        field = next((f for f in fields if f["path"] == edit.get("path")), {})
        if not field and edit.get("op") != "remove":
            raise ValueError("找不到字段")
        source = edit_source(source, baseline, {**edit, "comment": field.get("comment", "")},
                             key in CLIENTS, "inherited" in field, "overridden" in field)
        fields = document_fields(key, source, current)
    return source, fields
