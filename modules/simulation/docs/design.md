# Simulation 设计

Clock 按频率和最大追帧数构造。accumulate 接收毫秒并返回步数，backlog 保存不足一步的时间，dropped 只反映本次被丢弃的毫秒数。不同场景各持有自己的时钟。due 按 tick 和 ID 分配更新时隙，频率为零或不低于基础频率时每步执行。

budget.hpp 提供数量与墙钟时间软限制，逾期任务可以越过预算。executor.hpp 中的 Executor 接收独立任务，异常由返回的 future 传播，销毁前排空队列。宿主负责互斥、顺序与生命周期，同一场景不能同时派发两次。
