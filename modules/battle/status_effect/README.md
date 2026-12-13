# StatusEffect 状态效果

每个目标独立持有一个 `EffectSet`。宿主提供效果定义、来源和时间，读取事件或聚合标签，自行执行伤害、数值修正与动作限制。核心只依赖 C++20 标准库。

[设计契约](docs/design.md) · [公开接口](include/gamekit/status_effect/effect_set.hpp) · [示例](demo/main.cpp) · [用例](tests/status_effect_test.cpp) · [基准](tests/status_effect_benchmark.cpp)

## 使用

```cpp
#include <gamekit/status_effect/status_effect.hpp>

using namespace gamekit::status_effect;

void simulate() {
    EffectSet effects;
    Events events;
    const EffectDefinition pulse{1, 3, 1, 4, StackPolicy::stack, 3};
    const auto id = effects.apply(pulse, 42, &events);
    if (!id || !effects.advance(3, &events)) return;
    // 依次收到添加、三次周期触发和过期事件。
}
```

`apply` 返回非零实例编号，`remove`、`remaining` 和 `stacks` 按实例编号操作。`contains` 和 `remove_by_effect` 使用效果定义编号。`remove_by_source` 按来源移除，`remove_by_tags` 匹配任意指定标签。每次传入的事件列表由宿主消费和清空。

## 独立接入

复制 `modules/battle/status_effect/` 后用 `add_subdirectory` 接入，链接 `gamekit::status_effect`。读取 [YAML 模板](templates/example.yaml) 时另链接 `gamekit::status_effect_yaml`，包含 `gamekit/status_effect/template_loader.hpp` 并调用 `load_template(path)`。加载器需要本地 yaml-cpp 0.7+，应在初始化时完成解析。

在仓库根目录可用以下命令单独构建纯核心。去掉关闭 YAML 的参数可同时验证模板加载器。

```sh
cmake -S examples/standalone -B build/isolated/status_effect -DMODULE=status_effect -DGAMEKIT_STATUS_EFFECT_YAML=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/status_effect --config Release
ctest --test-dir build/isolated/status_effect -C Release --output-on-failure
build/isolated/status_effect/status_effect/status_effect_benchmark
```

多配置生成器的可执行文件位于 `status_effect/Release/`。基准对一万个独立集合分别推进 500 步，每步 0.02 秒，记录周期与过期事件总数及耗时。
