"""只替换被编辑节点的源码，保留其余字段的顺序、注释与换行。"""
import json
import re

import yaml
from yaml.nodes import MappingNode, ScalarNode, SequenceNode


def _encode(value, json_mode):
    text = json.dumps(value, ensure_ascii=False, allow_nan=False)
    # PyYAML 需要带小数点的指数表示法，才能将小数回读为数字。
    if not json_mode and isinstance(value, float) and "e" in text and "." not in text:
        return text.replace("e", ".0e")
    return text


def _locate(source, path, inherited=False):
    if not isinstance(path, str) or not re.fullmatch(r"[^.\[\]]+(?:\[\d+\]|\.[^.\[\]]+)*", path):
        raise ValueError("无效字段路径")
    node = yaml.compose(source, Loader=yaml.SafeLoader)
    parents = []
    rest = path
    while rest:
        if isinstance(node, MappingNode):
            # 模型资源 ID 本身含点，按完整键匹配，例如 animations.quaternius_ual2。
            matches = [(len(k.value), j) for j, (k, _) in enumerate(node.value)
                       if rest == k.value or rest.startswith((k.value + ".", k.value + "["))]
            length, index = max(matches, default=(0, None))
            if index is None:
                if inherited and "[" not in rest:
                    return node, parents, rest.split(".")
                raise ValueError(f"找不到字段 {path}")
            child = node.value[index][1]
        elif isinstance(node, SequenceNode) and rest.startswith("["):
            length = rest.index("]") + 1
            index = int(rest[1:length - 1])
            if index >= len(node.value):
                raise ValueError(f"找不到字段 {path}")
            child = node.value[index]
        else:
            raise ValueError(f"找不到字段 {path}")
        parents.append((node, index))
        node = child
        rest = rest[length:].removeprefix(".")
    return node, parents, []


def _end(node, source):
    # 块集合的 end_mark 会越过尾注和空行，实际内容以最后一个子节点为准。
    while not isinstance(node, ScalarNode) and not node.flow_style:
        node = node.value[-1][1] if isinstance(node, MappingNode) else node.value[-1]
    end = node.end_mark.index
    if isinstance(node, ScalarNode) and node.style in ("|", ">") and source[end - 1] == "\n":
        end -= 2 if source[end - 2] == "\r" else 1
    return end


def _line_end(source, node):
    pos = source.find("\n", _end(node, source))
    if pos == -1:
        return len(source)
    return pos - 1 if source[pos - 1] == "\r" else pos


def _item_start(source, sequence, index):
    if index == 0:
        return sequence.start_mark.index
    # 数组元素的 start_mark 指向值本身，前面的短横线可能另占一行。
    start = _end(sequence.value[index - 1], source)
    column = sequence.start_mark.column
    dash = re.search(r"(?m)^" + " " * column + r"-(?=\s|$)", source[start:])
    if not dash:
        raise ValueError("找不到数组项起点")
    return start + dash.end() - 1


def _append(source, node, text, newline):
    if node.flow_style:
        pos = _end(node, source) - 1
        if node.value:
            last = node.value[-1][1] if isinstance(node, MappingNode) else node.value[-1]
            pos = _end(last, source)
            text = ", " + text
    else:
        pos = _line_end(source, node)
        text = newline + " " * node.start_mark.column + text
    return source[:pos] + text + source[pos:]


def _add(source, node, edit, json_mode, newline):
    if not isinstance(node, SequenceNode):
        raise ValueError("只能向数组添加元素")
    if "value" in edit:
        text = ("" if node.flow_style else "- ") + _encode(edit["value"], json_mode)
    elif not node.value:
        raise ValueError("空数组需要提供首项")
    elif node.flow_style:
        last = node.value[-1]
        text = source[last.start_mark.index:_end(last, source)]
    else:
        start = _item_start(source, node, len(node.value) - 1)
        text = source[start:_line_end(source, node)]
    return _append(source, node, text, newline)


def _override(source, node, missing, edit, json_mode, newline):
    value = _encode(edit["value"], json_mode)
    if node.flow_style:
        for key in reversed(missing[1:]):
            value = "{" + json.dumps(key) + ": " + value + "}"
        text = json.dumps(missing[0]) + ": " + value
    else:
        comment = " ".join((edit.get("comment") or "覆盖父模板字段").splitlines())
        text = f"{missing[-1]}: {value} # {comment}"
        for i in reversed(range(len(missing) - 1)):
            indent = " " * (node.start_mark.column + 2 * (i + 1))
            text = f"{missing[i]}: # 覆盖父模板配置" + newline + indent + text
    return _append(source, node, text, newline)


def _remove(source, parents, override):
    parent, index = parents.pop()
    # 父模板深合并映射。撤销最后一个覆盖时连同空容器移除，避免留下 null。
    if override:
        if not isinstance(parent, MappingNode):
            raise ValueError("只能恢复映射字段的继承")
        while len(parent.value) == 1 and parents and isinstance(parents[-1][0], MappingNode):
            parent, index = parents.pop()
    elif not isinstance(parent, SequenceNode):
        raise ValueError("只能删除数组项")
    mapping = isinstance(parent, MappingNode)
    items = parent.value
    first, last = items[index] if mapping else (items[index], items[index])
    start, end = first.start_mark.index, _end(last, source)
    if parent.flow_style:
        # 只在相邻元素的空隙里去掉逗号，跳过注释中的标点。
        if index + 1 < len(items):
            following = items[index + 1][0] if mapping else items[index + 1]
            left, right = end, following.start_mark.index
            end = right
        elif index:
            prev = items[index - 1][1] if mapping else items[index - 1]
            left, right = _end(prev, source), start
            start = left
        else:
            left, right = end, parent.end_mark.index - 1
            end = right
        gap = re.sub(r"(#[^\n]*)|,[ \t]*", r"\1", source[left:right])
        return source[:start] + gap + source[end:]
    if not mapping:
        start = _item_start(source, parent, index)
    end = _line_end(source, last)
    if len(items) == 1:
        return source[:start] + ("{}" if mapping else "[]") + source[end:]
    line = source.rfind("\n", 0, start) + 1
    if source[line:start].strip():
        # 紧凑写法 "- key: value" 的首个字段与上层数组共用一行。
        next_start = items[1][0].start_mark.index if mapping else _item_start(source, parent, 1)
        return source[:start] + source[next_start:]
    if end == len(source):
        return source[:line].removesuffix("\n").removesuffix("\r")
    return source[:line] + source[source.index("\n", end) + 1:]


def edit_source(source: str, baseline: str, edit: dict, json_mode: bool,
                inherited: bool = False, overridden: bool = False) -> str:
    op, path = edit.get("op"), edit.get("path")
    newline = "\r\n" if "\r\n" in source else "\n"
    node, parents, missing = _locate(source, path, inherited and op == "set")
    if op == "add":
        return _add(source, node, edit, json_mode, newline)
    if op == "remove" or (op == "reset" and overridden):
        return _remove(source, parents, op == "reset")
    start, end = node.start_mark.index, _end(node, source)
    if op == "reset":
        original, _, _ = _locate(baseline, path)
        if isinstance(node, SequenceNode) and not node.flow_style:
            end = _line_end(source, node)
        if isinstance(original, SequenceNode) and not original.flow_style:
            line = source.rfind("\n", 0, start) + 1
            if node.start_mark.column == original.start_mark.column and not source[line:start].strip():
                text = baseline[original.start_mark.index:_line_end(baseline, original)]
            else:
                # 整个列表已被改写成行内形式，沿用当前布局，避免破坏上层缩进。
                original.flow_style = True
                text = yaml.serialize(original, allow_unicode=True, width=len(baseline)).rstrip()
        elif isinstance(original, ScalarNode) and original.style in ("|", ">"):
            text = _encode(original.value, json_mode)
        else:
            text = baseline[original.start_mark.index:_end(original, baseline)]
        text = text.replace("\r\n", "\n").replace("\n", newline)
    elif op == "set" and "value" in edit and not isinstance(edit["value"], (list, dict)):
        if missing:
            return _override(source, node, missing, edit, json_mode, newline)
        if not isinstance(node, ScalarNode):
            raise ValueError("只能修改标量")
        text = _encode(edit["value"], json_mode)
    else:
        raise ValueError("无效的字段编辑操作")
    if start == end:
        text = " " + text
    if isinstance(node, ScalarNode) and node.style in ("|", ">"):
        # 块标量头上的注释位于节点范围之内，转成单行字符串时单独保留。
        header = source[start:end].split("\n", 1)[0].rstrip("\r")
        if "#" in header:
            text += " " + header[header.index("#"):]
    return source[:start] + text + source[end:]
