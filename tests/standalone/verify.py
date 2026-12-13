"""在空白工程中依次验证每个模块，使用本机已有工具和 SDK。"""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]


def verify(module, work):
    name = module.name
    source = work / "tests" / "standalone"
    build = work / "build"
    source.mkdir(parents=True)
    shutil.copy2(ROOT / "tests/standalone/CMakeLists.txt", source)
    shutil.copytree(module, work / module.relative_to(ROOT))
    if name in {"movement", "spatial"}:
        shutil.copytree(ROOT / "common", work / "common")

    subprocess.run(["cmake", "-S", source, "-B", build, f"-DMODULE={name}",
                    "-DBUILD_TESTING=ON", "-DCMAKE_BUILD_TYPE=Release"], check=True)
    subprocess.run(["cmake", "--build", build, "--config", "Release"], check=True)
    ctest = ["ctest", "--test-dir", build, "-C", "Release"]
    report = subprocess.check_output([*ctest, "--show-only=json-v1"])
    tests = json.loads(report)["tests"]
    enabled = {test["name"] for test in tests
               if not any(p["name"] == "DISABLED" and p["value"] for p in test["properties"])}
    missing = {f"{name}.core", f"{name}.demo"} - enabled
    if missing:
        raise RuntimeError(f"缺少测试 {sorted(missing)}")
    subprocess.run([*ctest, "--output-on-failure", "--no-tests=error"], check=True)

    # 多配置生成器将可执行文件放入配置子目录。
    directory = build / name
    if (directory / "Release").is_dir():
        directory /= "Release"
    suffix = ".exe" if os.name == "nt" else ""
    subprocess.run([directory / f"{name}_benchmark{suffix}"], cwd=directory, check=True)


def main():
    if not shutil.which("cmake") or not shutil.which("ctest"):
        sys.exit("需要 CMake 3.20+ 和 CTest，请将本机 CMake 的 bin 目录加入 PATH 后用 cmake --version 和 ctest --version 核对")
    modules = sorted(path for path in (ROOT / "modules").glob("*/*")
                     if path.is_dir() and path.parent.name != "integration")
    if not modules:
        sys.exit("未发现模块")
    if len({module.name for module in modules}) != len(modules):
        sys.exit("模块名必须在所有分类中唯一")
    if sys.argv[1:]:
        requested = set(sys.argv[1:])
        unknown = requested - {module.name for module in modules}
        if unknown:
            sys.exit("未知模块 " + ", ".join(sorted(unknown)))
        modules = [module for module in modules if module.name in requested]
    failures = []
    for module in modules:
        print(f"=== {module.name} ===", flush=True)
        try:
            with tempfile.TemporaryDirectory(prefix="gamekit-") as folder:
                verify(module, Path(folder))
        except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
            print(f"{module.name} 验证失败，{error}", file=sys.stderr)
            failures.append(module.name)
    if failures:
        sys.exit("未通过的模块 " + ", ".join(failures))
    print(f"{len(modules)} 个模块均完成独立构建、测试、示例和基准")


if __name__ == "__main__":
    main()
