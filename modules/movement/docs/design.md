# Movement 设计

宿主持有 MotionState、Impulse 和可选的 Steering。step 的时间单位为秒，物理位移单位为米。输入含移动意图、短时动作曲线和目标接近参数。受限时保留外力，闪避优先，手动输入可取消接近。每步最多提交一次合成位移，实际接近距离以碰撞后的进度为准。返回值表示是否仍在等待或接近目标。

ActorSpatialRules 由宿主提供投影、朝向、距离及方向传递，Operations 在使用期间必须有效。MotionPort 的回调在当前步内同步查询目标、调整速度和提交真实位姿。预测缺少目标时可设置 partial_world 等待。准入、按键映射、碰撞后端和效果结算均由调用方负责。跳跃命令使用 JumpInput，vertical_step 返回未处理碰撞的高度和速度。
