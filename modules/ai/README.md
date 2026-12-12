# AI / 通用 AI 算法库

C++20 无状态感知、最近目标/最高威胁/加权选敌、行为评分、移动方向、矩形阵型与批量决策。独立于引擎及其他模块；YAML 规则加载可选。原生 `gamekit::ai`、`gamekit::ai_api` 与独立 ai.wasm。

感知配置与行为表分离。`decide` 和 `decide_batch` 接收外部行为表，编号、条件和评分见[示例模板](templates/example.yaml)。计算无状态，无需快照。

- [设计与契约](docs/design.md)
- [C API](include/gamekit/ai/ai_api.h)
- [C++ API](include/gamekit/ai/ai_calculator.hpp)

```bash
./scripts/build.sh all
./build/dev/modules/ai/ai_demo modules/ai/templates/example.yaml
ctest --preset dev -R ai
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 验证动物觅食、跟随和竞争。真实导航、碰撞、行为状态及游戏时间由调用者管理；目前不提供行为树或通用 FSM。
