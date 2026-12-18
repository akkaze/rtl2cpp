# 步骤 ⑤ · varlat_mod（数据相关延迟单元）

> 对应 RTL：`rtl/varlat_mod.sv` · C++ 模型：`cpp_model/varlat_mod_cpp.h`

全系统唯一的**数据相关延迟**模块：数据原样直通，但处理拍数 = `bitwidth(din) + 1`。
它是顶层流水的**反压来源**，也是"latency 必须走返回值、不能用常量"的教学样本。

## 延迟档位

| din | bitwidth | latency（返回值） |
|---|---|---|
| 0 | 0 | 1 |
| 1 | 1 | 2 |
| 2..3 | 2 | 3 |
| 4..7 | 3 | 4 |
| 8..15 | 4 | 5 |
| … | … | … |
| 0x8000 | 16 | 17 |

## C++ 模型

```cpp
template <int DATA_W = 16>
class varlat_mod_cpp {
public:
    // 没有 LAT 常量：延迟由输入数据决定
    int compute(uint32_t din, uint32_t& dout) const
    {
        dout = din & mask<DATA_W>();  // 数据直通
        int bw = 0;
        for (int i = 0; i < DATA_W; ++i)
            if ((din >> i) & 1u) bw = i + 1;
        return bw + 1;                // latency 只能走返回值
    }
};
```

## latency 推导（FSM 逐拍）

RTL 是 IDLE / WAIT / DONE 三态 FSM：

- 拍 t（IDLE）：输入握手，`cnt <= lat-1`；`lat==1` 时直接进 DONE
- WAIT：每拍 `cnt--`，倒数到 1 进 DONE
- 拍 t+lat（DONE）：`out_valid=1`，下游 ready 则传出并回 IDLE

⇒ 输入握手到输出握手恰为 **lat 拍**，与 `compute()` 返回值一致。

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: varlat_mod(RTL)
mon: Monitor
sb: Scoreboard

drv -> dut: 拍 t：握手 din=4（bw=3, lat=4） {
  style.stroke: "#6c8ebf"
}
dut -> dut: 拍 t+1..t+3：WAIT 计数 {
  style.stroke: "#d79b00"
  style.stroke-dash: 3
}
dut -> mon: 拍 t+4：DONE，out_valid=1 {
  style.stroke: "#82b366"
}
mon -> sb: check((4), resp=t+4) {
  style.stroke: "#9673a6"
}
sb -> sb: (t+4)-t == 4 == bitwidth(4)+1 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

!!! warning "占用 ≠ latency"
    DONE 传出后还要回 IDLE 才能接下一笔，因此**连续两笔的接收间隔 = lat+1 拍**。
    单模块 latency 仍是 lat；多出来的 1 拍在顶层表现为吞吐瓶颈与排队，见[步骤⑨](top.md)。

## Driver / Monitor / Scoreboard 对拍

激励覆盖全部位宽档位（`0,1,2,3,4,7,8,15,16,…,0x8000,0xFFFF`）+ 60 笔随机。
runner 自动等待 `in_ready`（IDLE 才 ready），逐笔判定 `resp - issue == bitwidth(din)+1`。

对拍结果见 [对拍结果汇总](../verification.md)。
