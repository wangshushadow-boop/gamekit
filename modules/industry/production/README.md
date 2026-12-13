# Production 生产制作

Production 计算批量配方和实际耗时，每个生产单元独立维护一条串行队列。宿主决定材料来源、权限、等级、时钟和产物去向。核心只依赖 C++20 标准库。

[公开接口](include/gamekit/production/production.hpp) · [设计契约](docs/design.md) · [离线领取示例](demo/main.cpp) · [核心用例](tests/production_test.cpp) · [基准](tests/production_benchmark.cpp)

## 使用方式

1. 用 `make_plan(recipe, quantity, speed)` 生成一份冻结的生产计划。即时制作由宿主在一次库存事务中扣除 `inputs` 并发放 `outputs`。
2. 耗时生产使用 `prepare_start`，宿主在扣料事务的提交回调中调用 `queue.commit(change)`。未提交的计划不会占用队列。
3. 从 `get_job(id)` 读取当前版本，用 `state(now)`、`progress(now)`、`remaining_ms(now)` 查询进度。离线返回时直接传入新的绝对时间。
4. `prepare_cancel` 计算退料和后续排期，`prepare_claim` 计算领取内容。两者均须在入库能成功时提交。背包已满时丢弃候选，原任务保留。

## 独立接入

将 `modules/industry/production/` 复制到工程中，通过 `add_subdirectory` 接入并链接 `gamekit::production`。可选的 `gamekit::production_yaml` 使用本地 yaml-cpp 0.7+。`load_template(path)` 加载[独立配方](templates/example.yaml)，`parse_recipe(node)` 用于宿主目录内嵌的配方。

在仓库根目录可单独构建纯核心。去掉关闭 YAML 的参数可同时验证模板加载器。

```sh
cmake -S examples/standalone -B build/isolated/production -DMODULE=production -DGAMEKIT_PRODUCTION_YAML=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/production --config Release
ctest --test-dir build/isolated/production -C Release --output-on-failure
build/isolated/production/production/production_benchmark
```

多配置生成器的可执行文件位于 `production/Release/`。基准对容量为 8 的队列执行一万轮填满与领取，记录提交任务总数和耗时。
