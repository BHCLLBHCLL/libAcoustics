# 在线耦合算例中 FWH 采样开销实测（2026-12-07）

> 对象：`openfoam_laptop_thermal_transient_noise_poly_pcwe_dm2`（pimplePcweFoam + libPCWE，48 ranks）
> 主机：2 × AMD EPYC 7R32（96 核，SMT 关闭），2 NUMA node，123 GB
> 方法：运行中只读日志时间戳 + /proc 采样，未中断作业
> 关联：libPCWE 仓库 `docs/performance-2026-12-07.md`（完整硬件/求解器剖析）
>
> 同日稍后的另一次整机采样写成独立章节，不修改本文，也不更新本文的 0.3 s/步：
> [performance-hw-2026-12-08.md](performance-hw-2026-12-08.md)
> （`libAcoustics_analysis.md` §18）。

---

## 0. 结论

| # | 结论 | 实测 |
|---|------|------|
| 1 | **FWH 在线采样不是该算例的瓶颈**：两个 FfowcsWilliamsHawkings 对象合计 **0.3 s/步**，占总步时 26.4 s 的 **1.1%** | 日志阶段时间戳，5 步一致 |
| 2 | 两个对象每步都对同一组表面采样（`FwhImpellers` 与 `FwhImpellersFixedDelay`），工作重复一份 | `system/fwhControl` |
| 3 | 不存在 "master 串行做 FWH" 的失衡：48 个 rank 在 40 s 窗口内 CPU 均为 39.6 s | 每 rank CPU 采样 |
| 4 | 该结果**修正**了 libPCWE `PCWE_DEV.md` §C.16.2 的一个推断：96 核负加速不应归因于 FWH | 见 §4 |
| 5 | 性能优化的重点在 AMI 重建（7.1 s）与线性求解（11.8 s），不在本库 | 见 libPCWE 文档 |

---

## 1. 配置

`system/fwhControl`（两个对象共用 `system/commonSettings`）：

| 项 | 值 |
|---|---|
| 对象 | `FwhImpellers`、`FwhImpellersFixedDelay` |
| 公式 | Farassat1A |
| 表面 | impeller1（`PartSurface_impeller1`）、impeller2、laptop_wall（7 个壁面 patch） |
| 观测点 | `mic`（一个） |
| 插值 | `cellPoint` |
| 采样频率 | `probeFrequency 1`（每个时间步） |
| 运动 | `nonUniformSurfaceMotion true`（滑移网格面速度） |
| 输出 | `writeFft false`；force/moment 每步写 |
| 清理 | `cleanFreq 100` |
| 窗口 | `timeStart 0.1 / timeEnd 0.2` |

## 2. 测量方法

1. 对 master 日志做 20 ms 粒度时间戳：`Time = ...` → `ExecutionTime = ...`
   之间是流动步；`writing force and moment files` / `Starting acoustics probe`
   / `OAP` / `Acoustic pressure` 是 FWH 的输出块。
2. 两个 FWH 块（每对象一块）之间的墙钟间隙合计即 FWH 采样开销。
3. 每 rank CPU（utime+stime，40 s 窗口）用于排除单 rank 串行。

工具：libPCWE 仓库 `tools/hwprobe/log_phase_timer.py`、`rank_cpu.py`。

## 3. 结果

| 指标 | 值 |
|---|---|
| FWH 合计（2 对象） | **0.30 s/步** |
| 单对象 | ≈0.15 s/步 |
| 占步时（26.4 s） | 1.1% |
| force/moment 输出 | 每对象约 1.1 MB / 3 596 步（≈300 B/步） |
| 主从失衡 | 无：48 ranks CPU 39.6 s / 40 s |
| 内存 | 表面历史未造成可观测的 rank 间差异 |

采样块内部（`OAP` 三行 + `Acoustic pressure` + observer）本身只有 0.1 s 量级，
说明当前分支的快路径（导数历史一次分配、每麦克风一条观测时间网格、
`gatherAndMerge` 移出积分路径）在生产规模下确实生效。

## 4. 与历史数据、PCWE_DEV §C.16.2 的关系

- `libAcoustics_analysis.md` §0.1：最初 v2412 每步约 **98 分钟**，主因是
  `tdPrimitive::dot` 里逐面 `List::resize` 的平方分配；修复后"声学开销降到
  流动以下"。本次实测 0.3 s/步与"流动以下"一致。
- `PCWE_DEV.md` §C.16.2 曾把"96 核负加速"归因于 AMI 重建、FWH 面源积分与
  压力方程全局归约。实测 FWH 仅占 1.1%，**不构成负加速主因**；负加速主要来自
  AMI 重建与线性求解（见 libPCWE 文档 §4）。
- 注意：本算例每步 0.25° 旋转、Δθ 与界面面距同量级，FWH 面速度与
  `nonUniformSurfaceMotion` 的路径每步都在跑，因此 0.3 s 是"每步都采样"的成本，
  不是稀疏采样。

## 5. 建议

| 编号 | 建议 | 收益/风险 |
|---|---|---|
| R1 | **合并两个 FWH 对象**：`FwhImpellersFixedDelay` 与 `FwhImpellers` 表面、观测点、公式相同，仅 `fixedResponseDelay` 不同。保留一个在线对象，另一份由前者的时域输出离线重算，或至少确认诊断用途后再保留 | 省 ~0.15 s/步（0.6%）；风险：需保证 C.16.4 的对比口径不变 |
| R2 | `probeFrequency 1` 保持不变（该算例需要每步采样以覆盖目标频段）；若未来只关心 <2 kHz，可降到 2–4 | 采样减半，但会混叠高频，需评估 |
| R3 | force/moment 文件改为按 `writeInterval` 或缓冲批量写；当前每步 open/append/close 两个文件 | 微小（<0.05 s/步），但减少 I/O 抖动 |
| R4 | 本库无需为该算例做进一步性能优化；等 AMI/线性求解优化落地后，FWH 占比会升到 ~4%，仍不是优先项 | — |
| R5 | 若未来给 FWH 加"只在 `writeTime` 采样"的开关，注意本算例的 `probeFrequency` 语义与 `timeStart/timeEnd` 窗口（C.16.3 的坑：窗口必须覆盖运行区间） | 正确性 |

## 6. 复现

```bash
# 在算例目录，对生产日志只读 tail
python3 /path/to/libPCWE/tools/hwprobe/log_phase_timer.py log.pimplePcweFoam 120

# 每 rank CPU（确认没有单 rank 串行做 FWH）
python3 /path/to/libPCWE/tools/hwprobe/rank_cpu.py 40
```

输出中各阶段与 FWH 块的对应关系见该脚本的解析规则；FWH 块在
`ExecutionTime` 行之后、下一 `Courant Number` 行之前。

配套的算例级候选配置（`fvSolution.opt`、`Allrun.pinned`）复制在
[`../config/`](../config/README.md)，仅作参考；FWH 侧配置本次未改。

---

*绝对时间来自 48 rank、9 M cells、Δt=6.944e-6 的在线耦合运行；不同网格/进程数
不可直接混用（与 `libAcoustics_analysis.md` 的口径说明一致）。*
