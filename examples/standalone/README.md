# 独立接入与基准

在仓库根目录执行以下命令。每个目录只加载一个目标模块及其必要的公共类型。测试直接调用公开接口，基准使用独立示例数据。各基准的计时范围见对应实现，校验和值用于确认工作量。不同模块的耗时不可横向比较。

```sh
for m in actor movement simulation spatial; do
    cmake -S examples/standalone -B "build/isolated/$m" -DCMAKE_BUILD_TYPE=Release -DMODULE="$m"
    cmake --build "build/isolated/$m" -j2
    ctest --test-dir "build/isolated/$m" --output-on-failure
    "build/isolated/$m/${m}_benchmark"
done
```

| 模块 | 示例工作量 |
| --- | --- |
| Actor | 注册十万个实体并逆序按 ID 查找 |
| Movement | 十万次竖直运动积分和水平平移，落地后按不同蓄力时间起跳 |
| Simulation | 十万帧变长输入，60 Hz 固定步与 64 个对象的 17 Hz 错峰调度 |
| Spatial | 十万次网格更新与精确查询，最多 4,096 个对象 |

## 独立玩法模块

需要 C/C++20 工具链和 yaml-cpp 0.7+。每个构建只加载单个模块，包含独立的 C 接口、C++ 核心、YAML、演示及基准。

```sh
for m in character inventory equipment economy; do
    cmake -S examples/standalone -B "build/isolated/$m" -DCMAKE_BUILD_TYPE=Release -DMODULE="$m"
    cmake --build "build/isolated/$m" -j2
    ctest --test-dir "build/isolated/$m" --output-on-failure
    "build/isolated/$m/$m/${m}_benchmark"
done
```

[跨模块基准和压测](../../composition/README.md) 使用根工程构建。
