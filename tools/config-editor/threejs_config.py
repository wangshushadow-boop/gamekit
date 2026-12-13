"""网页端按键和镜头的发布约束，与 bindings.mjs、input.mjs 和 planet-lod.mjs 一致。"""
import math
import sys

from input_config import require_fields, validate_bindings


def _camera(value, baseline):
    for section in ("camera", "universe", "lod"):
        require_fields(value[section], baseline[section], section)
        for key, number in value[section].items():
            if type(number) not in (int, float) or not 0 < number <= sys.float_info.max:
                raise ValueError(f"{section}.{key} 必须是有限正数")
    camera, universe, lod = value["camera"], value["universe"], value["lod"]
    for low, high in (("min_distance", "max_distance"), ("focus_start", "focus_end"), ("min_pitch", "max_pitch")):
        if camera[low] >= camera[high]:
            raise ValueError(f"camera.{low} 必须小于 camera.{high}")
    if camera["max_pitch"] >= math.pi / 2 or camera["fit_margin"] < 1:
        raise ValueError("camera.max_pitch 须小于 π/2 弧度，fit_margin 不得小于 1")
    if universe["point_min_px"] > universe["point_max_px"]:
        raise ValueError("universe.point_min_px 不得大于 point_max_px")
    for low, high in (("surface_fade_start", "surface_fade_end"), ("space_fade_start", "space_fade_end"),
                      ("sphere_fade_start_px", "sphere_fade_end_px")):
        if lod[low] >= lod[high]:
            raise ValueError(f"lod.{low} 必须小于 lod.{high}")


def validate(path: str, value: dict, baseline: dict, online: bool) -> None:
    # 两份文档均可在线整体替换，发布到文件和会话执行相同约束。
    require_fields(value, baseline, path)
    if type(value.get("schema_version")) is not int or value["schema_version"] != 1:
        raise ValueError(f"{path} 的 schema_version 必须为整数 1")
    if path == "config/input.yaml":
        validate_bindings(value["bindings"], baseline["bindings"])
    elif path == "threejs/camera.yaml":
        _camera(value, baseline)
    else:
        raise ValueError(f"未知的网页客户端配置 {path}")
