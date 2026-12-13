"""两个客户端共享物理键协议及按键冲突规则。"""
import re


NAMED_KEYS = frozenset("""
    ArrowUp ArrowDown ArrowLeft ArrowRight Shift Ctrl Alt Space Tab Home End PageUp PageDown
    Insert Delete Backspace Minus Equal BracketLeft BracketRight Backslash Semicolon Quote
    Comma Period Slash Backquote MouseLeft MouseMiddle MouseRight MouseBack MouseForward
""".split())


def require_fields(value, expected, path):
    if not isinstance(value, dict) or value.keys() != set(expected):
        raise ValueError(f"{path} 字段集合与客户端不匹配")


def validate_bindings(bindings, defaults):
    require_fields(bindings, defaults, "bindings")
    used = set()
    for action, row in bindings.items():
        path = f"bindings.{action}"
        require_fields(row, {"label", "keys"}, path)
        if not isinstance(row["label"], str) or not row["label"].strip():
            raise ValueError(f"{path}.label 必须是非空名称")
        keys = row["keys"]
        if not isinstance(keys, list) or len(keys) > 2:
            raise ValueError(f"{path}.keys 必须是最多含两个按键的列表")
        for key in keys:
            if not isinstance(key, str) or (key not in NAMED_KEYS and not re.fullmatch(r"Key[A-Z]|Digit[0-9]|F(?:[1-9]|1[0-2])", key)):
                raise ValueError(f"{path}.keys 包含不支持的按键 {key}")
            if key in used:
                raise ValueError(f"{path}.keys 重复绑定了 {key}")
            used.add(key)
