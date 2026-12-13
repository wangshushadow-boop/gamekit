"""桌面端配置约束。在线调整只能使用当前工程已经导入的资源和骨架。"""
import re
import sys

from input_config import require_fields, validate_bindings


def _check(condition, message):
    if not condition:
        raise ValueError(message)


def _shape(value, base, path):
    if isinstance(base, dict):
        require_fields(value, base, path)
        for key, old in base.items():
            _shape(value[key], old, f"{path}.{key}")
    elif isinstance(base, list):
        _check(isinstance(value, list) and len(value) == len(base), f"{path} 列表长度与客户端不匹配")
        for index, old in enumerate(base):
            _shape(value[index], old, f"{path}[{index}]")
    elif type(base) in (int, float):
        _check(type(value) in (int, float) and abs(value) <= sys.float_info.max, f"{path} 必须是有限数")
    elif isinstance(base, str):
        _check(isinstance(value, str) and value.strip(), f"{path} 必须是非空字符串")
    else:
        _check(type(value) is type(base), f"{path} 的类型与客户端不匹配")


def _presentation(data, base, online):
    _check(type(data["schema_version"]) is int and data["schema_version"] == 1, "表现配置版本必须为整数 1")
    for key, visual in data["buildings"].items():
        _check(visual in ("bench", "cabin", "warehouse", "farmland", "furnace"), f"建筑 {key} 的外观无效")
    assets = data["assets"]
    if online:
        _check(assets["scene_assets"] == base["assets"]["scene_assets"], "场景资源变更需要重新构建")
    for key, row in assets["bindings"].items():
        _check(row["height_m"] > 0, f"{key}.height_m 必须大于零")
        old = base["assets"]["bindings"][key]
        if online:
            _check(row["asset_id"] == old["asset_id"] and row.get("animations") == old.get("animations"),
                   f"{key} 的素材或动作变更需要重新构建")
        if "rig" in row:
            _check(any(row["rig"]["grip_quaternion"]), f"{key} 的握柄四元数不能全为零")
            if online:
                for field, value in row["rig"].items():
                    if field not in ("grip_offset_m", "grip_quaternion"):
                        _check(value == old["rig"][field], f"{key}.rig.{field} 变更需要重新构建")
    for item, old in zip(data["equipment"], base["equipment"]):
        name = item["visual"]
        _check(item["anchor"] in ("main_hand", "off_hand", "head", "chest", "leg_l", "leg_r", "foot_l", "foot_r"),
               f"{name} 的装备挂点无效")
        if online:
            _check(name == old["visual"] and item.get("role") == old.get("role"), "会话内不能改变装备外观标识或用途")
        for part, previous in zip(item["parts"], old["parts"]):
            _check(min(part["size_m"]) > 0, f"{name} 的部件尺寸必须大于零")
            _check(re.fullmatch(r"#[0-9a-fA-F]{6}", part["color"]), f"{name} 的颜色必须为 #RRGGBB")
            if online:
                _check(part.get("role") == previous.get("role"), f"会话内不能改变 {name} 的部件用途")


def validate(path: str, value: dict, baseline: dict, online: bool) -> None:
    if path == "input_defaults.yaml":
        validate_bindings(value, baseline)
        return
    _shape(value, baseline, path)
    if path == "config/presentation.yaml":
        _presentation(value, baseline, online)
    elif path == "input_behavior.yaml":
        _check(0 <= value["camera_look_up_deg"] <= 85, "仰角必须在 0 到 85 度之间")
        _check(value["lock_range_m"] > 0, "锁定范围必须大于零")
        _check(0.05 <= value["double_tap_window_s"] <= 1, "双击间隔必须在 0.05 到 1 秒之间")
    elif path == "movement_visual.yaml":
        if online:
            _check(value["jump_prepare_clip"] == baseline["jump_prepare_clip"], "更换跳跃准备动画须重新构建并验证模型片段")
        for key in ("jump_prepare_sample_phase", "jump_prepare_idle_weight", "jump_prepare_move_weight"):
            _check(0 <= value[key] <= 1, f"{key} 必须在 0 到 1 之间")
        _check(value["jump_prepare_blend_speed"] > 0, "跳跃准备混合速度必须大于零")
        _check(0 < value["roll_turn_in_phase"] < value["roll_turn_out_phase"] < 1, "翻滚转入和转出进度必须在 0 到 1 之间且依次递增")
    elif path == "render_performance.yaml":
        _check(value["tile_m"] >= 1 and value["mesh_lod_bias"] > 0 and value["shadow_distance_m"] >= 0,
               "合批边长至少为 1 米，细节偏置必须大于零，阴影距离不得为负")
        limit = value["pool_limit"]
        _check(0 <= limit <= 1024 and limit == int(limit), "对象池上限必须为 0 到 1024 的整数")
    elif path == "combat_feedback.yaml":
        for key, number in value.items():
            if key not in ("debug_enabled", "impact_volume_db"):
                _check(number > 0, f"{key} 必须大于零")
        for key in ("debug_sample_limit", "trail_max_samples", "particle_count", "max_effects_per_update"):
            _check(value[key] == int(value[key]), f"{key} 必须是整数")
        _check(8 <= value["debug_sample_limit"] <= 512, "调试采样数必须在 8 到 512 之间")
        _check(2 <= value["trail_max_samples"] <= 64, "拖尾采样数必须在 2 到 64 之间")
    else:
        raise ValueError(f"未知的桌面客户端配置 {path}")
