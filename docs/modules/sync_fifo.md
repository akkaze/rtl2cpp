# 步骤 ⑦ · sync_fifo（同步 FIFO）

> 对应 RTL：`rtl/stream_system.sv` 中 `sync_fifo` · C++ 模型：`cpp_model/sync_fifo_cpp.h`

存储模块：读写指针 + 环形 RAM，深度 8。**不做任何数据变换**，语义是存储与排队。

## C++ 模型：恒等映射 + 存储延迟

```cpp
template <int DATA_W = 16, int DEPTH = 8>
class sync_fifo_cpp {
public:
    static constexpr int LAT = 1;   // 写入后下一拍可读

    int compute(uint32_t din, uint32_t& dout) const
    {
        dout = din & mask<DATA_W>();  // 恒等映射
        return LAT;
    }
};
```

**为什么 compute 是恒等映射**：FIFO 的功能就是"进什么、出什么"，数据通路无变换；
真正重要的是**队列行为**（缓冲、排队、反压），这部分显式外置——
顶层仿真器用 `std::deque` 持有队列，TB 用 valid/ready 握手还原它。
这是"时序状态外置"契约在存储模块上的体现。

## latency 推导

同步写、组合读：拍 t 写入 `mem[wr_ptr]`，`rd_ptr` 下一拍才能看到非空 ⇒ **LAT = 1**。
在 `out_ready` 恒 1、连续供数时，逐笔 `resp - issue == 1` 恒成立（队列稳态每拍一进一出）。

## Driver / Monitor / Scoreboard 对拍

`tb::StreamEnv`（`StreamDriver` + `StreamMonitor` + `Scoreboard`），
激励 `0..15` + 100 笔随机，逐笔判定数据恒等与 `lat == 1`。

```d2
direction: down
**.style.font-size: 20
(** -> **)[*].style.font-size: 20
(** -> **)[*].style.stroke: "#6c8ebf"

drv: Driver {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
fifo: sync_fifo\nDEPTH=8\n写入→下拍可读 {
  shape: cylinder
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
mon: Monitor {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}

drv -> fifo: 拍 t：写入 din {
  style.stroke: "#6c8ebf"
  style.stroke-width: 2
}
fifo -> mon: 拍 t+1：读出 din（恒等） {
  style.stroke: "#82b366"
  style.stroke-width: 2
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
