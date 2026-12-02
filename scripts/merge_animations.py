"""离线合并同骨骼 glTF 动画，只复制动画访问器与轨道。"""
import copy
import json
import struct


def unpack_glb(data):
    if len(data) < 20 or struct.unpack_from("<4sII", data) != (b"glTF", 2, len(data)):
        raise ValueError("GLB 文件头非法")
    size, kind = struct.unpack_from("<I4s", data, 12)
    if kind != b"JSON" or 20 + size + 8 > len(data):
        raise ValueError("GLB JSON 块非法")
    doc = json.loads(data[20:20 + size])
    offset = 20 + size
    length, kind = struct.unpack_from("<I4s", data, offset)
    if kind != b"BIN\0" or offset + 8 + length != len(data):
        raise ValueError("GLB BIN 块非法")
    if len(doc.get("buffers", [])) != 1 or "uri" in doc["buffers"][0]:
        raise ValueError("只支持单 BIN 的 GLB")
    return doc, bytearray(data[offset + 8:])


def pack_glb(doc, data):
    data.extend(b"\0" * (-len(data) % 4))
    doc["buffers"][0]["byteLength"] = len(data)
    raw = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    raw += b" " * (-len(raw) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 28 + len(raw) + len(data))
            + struct.pack("<I4s", len(raw), b"JSON") + raw
            + struct.pack("<I4s", len(data), b"BIN\0") + data)


def merge_animations(base, sources):
    """sources: (GLB bytes, selected clip names)；同名动作使用独立资源包版本。"""
    doc, data = unpack_glb(base)
    target = {}
    for idx, node in enumerate(doc["nodes"]):
        name = node.get("name")
        if name:
            if name in target:
                raise ValueError("角色骨骼/节点名称重复：" + name)
            target[name] = idx
    output = doc.setdefault("animations", [])
    selected = set()
    for blob, wanted in sources:
        src, binary = unpack_glb(blob)
        clips = {a["name"]: a for a in src["animations"]}
        if not set(wanted) <= clips.keys() or selected.intersection(wanted):
            raise ValueError("动作缺失或重复：" + str(wanted))
        selected.update(wanted)
        views, accessors = {}, {}

        def accessor(index):
            if index in accessors:
                return accessors[index]
            item = copy.deepcopy(src["accessors"][index])
            if "sparse" in item or "extensions" in item:
                raise ValueError("不支持压缩或稀疏动画访问器")
            view_idx = item["bufferView"]
            if view_idx not in views:
                view = copy.deepcopy(src["bufferViews"][view_idx])
                if view.get("buffer", 0) != 0 or "extensions" in view:
                    raise ValueError("不支持外部或压缩动画缓冲区")
                start = view.get("byteOffset", 0)
                end = start + view["byteLength"]
                if start < 0 or end > len(binary):
                    raise ValueError("动画缓冲区越界")
                data.extend(b"\0" * (-len(data) % 4))
                view["byteOffset"] = len(data)
                view["buffer"] = 0
                data.extend(binary[start:end])
                views[view_idx] = len(doc["bufferViews"])
                doc["bufferViews"].append(view)
            item["bufferView"] = views[view_idx]
            accessors[index] = len(doc["accessors"])
            doc["accessors"].append(item)
            return accessors[index]

        for name in wanted:
            clip = copy.deepcopy(clips[name])
            for channel in clip["channels"]:
                binding = channel["target"]
                if binding["path"] not in ("translation", "rotation", "scale"):
                    raise ValueError("不支持非骨骼动画轨道")
                node = src["nodes"][binding["node"]]
                bone = node["name"]
                if bone not in target:
                    raise ValueError("角色缺少动画骨骼：" + bone)
                dest = doc["nodes"][target[bone]]
                # 同一基础骨架才能直接复制轨道；不同骨架应先重定向。
                for field, default in (("translation", [0, 0, 0]), ("rotation", [0, 0, 0, 1]), ("scale", [1, 1, 1])):
                    a, b = node.get(field, default), dest.get(field, default)
                    direct = max(abs(x-y) for x, y in zip(a, b))
                    inverse = max(abs(x+y) for x, y in zip(a, b)) if field == "rotation" else direct
                    if min(direct, inverse) > .002:
                        raise ValueError("骨骼基础姿态不同，需重定向：" + bone + "/" + field)
                binding["node"] = target[bone]
            for sampler in clip["samplers"]:
                sampler["input"] = accessor(sampler["input"])
                sampler["output"] = accessor(sampler["output"])
            output[:] = [a for a in output if a.get("name") != name]
            output.append(clip)
    return pack_glb(doc, data)
