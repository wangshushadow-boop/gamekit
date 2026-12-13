"""检查本地网页产物，不下载任何文件。"""
import json
from pathlib import Path
import sys
from prepare_assets import CATALOG, PRESENTATION, read_manifest, resolve_models, runtime_manifest, valid, source_models, prepared_name, prepared_bytes

SITE = Path(__file__).resolve().parents[1] / "build/web/site"


def check_site():
    required = ["index.html", "character.wasm", "inventory.wasm", "equipment.wasm", "combat.wasm",
                "spatial.wasm", "spatial.js", "spatial-client.js",
                "ai.wasm", "economy.wasm", "demo.html", "nautilus/index.html", "nautilus/main.js",
                "vendor/three.module.js", "vendor/addons/loaders/GLTFLoader.js", "vendor/addons/loaders/DRACOLoader.js",
                "vendor/addons/libs/draco/draco_decoder.js", "vendor/addons/libs/draco/draco_decoder.wasm", "vendor/addons/libs/draco/draco_wasm_wrapper.js",
                "nautilus/weather-view.js", "nautilus/camera.js", "nautilus/universe-view.js",
                "nautilus/planet-lod.mjs", "nautilus/live-rules.mjs", "nautilus/config/camera.yaml",
                "nautilus/input.mjs", "nautilus/config/input.yaml", "common/input/bindings.mjs", "common/input/settings.mjs",
                "nautilus/character-visual.js", "nautilus/config/presentation.yaml",
                "vendor/addons/utils/BufferGeometryUtils.js", "vendor/addons/utils/SkeletonUtils.js",
                "vendor/addons/libs/meshopt_decoder.module.js", "nautilus/art/catalog.json", "common/rendering/art-loader.js", "nautilus/art.js"]
    missing = [name for name in required if not (SITE / name).is_file()]
    try:
        presentation = read_manifest(PRESENTATION)
        models = resolve_models(read_manifest(CATALOG), presentation)
        if read_manifest(SITE / "nautilus/config/presentation.yaml") != presentation:
            missing.append("nautilus/config/presentation.yaml（需重新构建）")
        published = json.loads((SITE / "nautilus/art/catalog.json").read_text(encoding="utf-8"))
        if published != runtime_manifest(models):
            missing.append("nautilus/art/catalog.json（需重新构建）")
    except (OSError, ValueError, KeyError, TypeError) as error:
        print("资源清单检查失败：" + str(error), file=sys.stderr)
        models = []
        missing.append("nautilus/art/catalog.json")
    art = SITE / "nautilus/art"
    for item in source_models(models):
        if not valid(art / item["file"], item):
            missing.append("nautilus/art/" + item["file"])
    for model in models:
        if model.get("animation_sources"):
            try:
                if (art / prepared_name(model)).read_bytes() != prepared_bytes(model, art):
                    missing.append("nautilus/art/" + prepared_name(model))
            except (OSError, ValueError, KeyError, TypeError, IndexError):
                missing.append("nautilus/art/" + prepared_name(model))
    if missing:
        print("本地网页产物缺失或损坏：" + ", ".join(missing), file=sys.stderr)
        print("请在仓库根目录手动执行：\n  ./scripts/linux/setup.sh --web\n  ./scripts/linux/build.sh web", file=sys.stderr)
        return False
    return True


if __name__ == "__main__":
    raise SystemExit(0 if check_site() else 1)
