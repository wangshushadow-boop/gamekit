# Movement

提供重力积分、平移、曲线采样、冲量分步、位移限幅和分段轨迹预测。宿主提供同一参考系下的向量，决定运动优先级并提交位移。

- 目标 `gamekit::movement`
- [运动计算](include/gamekit/movement/motion.hpp) · [曲线采样](include/gamekit/movement/curve.hpp) · [轨迹与相遇预测](include/gamekit/movement/trajectory.hpp)
- [设计与状态所有权](docs/design.md)
- [运动测试](tests/movement_test.cpp) · [轨迹测试](tests/trajectory_test.cpp)

同一起点时刻，一方静止一秒后以 2 米/秒² 加速，另一方停在前方 4 米处。

```cpp
#include "gamekit/movement/trajectory.hpp"
using namespace gamekit::movement;

const TrajectorySegment travel[]{{1, {}}, {3, {2, 0, 0}}};
const TrajectorySegment hold[]{{4, {}}};
const Trajectory a{{}, {}, travel}, b{{4, 0, 0}, {}, hold};
const auto sample = sample_trajectory(a, 2);       // 第 2 秒，x 为 1 米
const auto result = predict_encounter(a, b, 1.75); // 第 2.5 秒进入范围，第 3 秒距离为零
```

在仓库根目录仅构建该模块并验证。

```sh
python3 tests/standalone/verify.py movement
```
