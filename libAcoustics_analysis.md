# libAcoustics Farassat 1A 分析与修改记录

> 分支：`v2412`（`origin/v2412`）
> 基准：最初 `v2412` 为 `04f8a7a`；本文写作时的分支头为 `72eea13`，本次在其上增加 patch 表面法向修复。
> 源码：`/home/ubuntu/programs/libAcoustics`
> 日期：2026-11-16（2026-11-17 补充实测对比、逐面 OAP/SPL/相干性分析与信息融合；2026-11-18 补充格式分析/A3；2026-11-18 补充叶轮 FW-H 数据的 FFT/A 计权/PSD 后处理；2026-11-23 补充 AMI 伪声定位与三算例对比；2026-11-25 补充 AMI 噪声改进建议；2026-11-26 补充 AMI/NCC 官方文档与文献调研；2026-11-26 补充 AMI 权重参数的可消除性分析；2026-11-29 补充 poly_v4、NCC 迁移与家族定量对比；2026-12-01 补充全案例复盘与伪噪声治理方法）

本文把十二类内容分开：

1. **性能分析**：最初 `v2412` 在 Windows 8 rank 算例上的平方分配、并行和内存问题；
2. **性能与正确性修改**：当前分支已经合入的导数分配、采样、Farassat 观测网格、面速度、多面求和等；
3. **patch 法向修复**：`laptop_wall` 的 7 个 patch 是闭合壁面，原质心启发式只翻转了 14.5% 的面，导致壁面压力载荷的符号和相消关系错误。本文给出源码路径、几何验证、修复方法和与 Cradle scFLOW 的差异；
4. **2026-11-17 实测复核与信息融合**：新库 `_m1` 与旧库 `_all` 的逐面 OAP、时域漂移、SPL、1/3 倍频程、A 计权、20–50 kHz 全频带、相关系数和能量预算对比。结论：法向修复解决了直流/低频（wall 20–200 Hz −20 dB），但 5–20 kHz 的壁面宽带几乎不变（+0.05 dB），总级仍比叶轮单独高约 19 dB。第 9 节把这些实测与 §5 的几何/源码分析逐项对应。
5. **2026-11-18 格式分析/A3**：确认 `_all_m1` 的时间 Euler、U 对流 upwind 为一阶，实际 maxCo 4.5–6.4；复制并清理 `_all_m3`，分析提高时间/空间阶次对高频数值噪声的作用，并把 A3（`backward` + `limitedLinearV 1` + `dt=2e-6` + 更紧 PIMPLE/压力容差）应用到 `_all_m3`，见第 10 节。
6. **2026-11-18 叶轮 FW-H 后处理**：对叶轮单独算例的 `acousticData/FwhImpellersFixedDelay-time.dat` 做 FFT、1/3 倍频程、A 计权和 PSD 修正，给出稳态窗口定义、OASPL 与 L_A 的差异以及可复现算法，见第 11 节。
7. **2026-11-23 AMI 伪声定位**：7300 Hz 峰不是叶频（叶轮实测 20 叶，BPF 2 kHz），而是 cyclicAMI 插值权重的 73 次/转几何误差；三算例对照（steady / transient / all_m1）确认权重阶次与声学峰 1:1 对应，见第 12 节。
8. **2026-11-25 AMI 噪声改进建议**：按“界面几何 → AMI/求解器设置 → 后处理”三层给出可执行措施，明确“减小 dt / 加低通”无效，并给出“权重阶次集中度 + BPF 族不变”的双判据，见第 13 节。
9. **2026-11-26 AMI/NCC 官方文档与文献调研**：AMI 非守恒是官方定性，NCC 用交线新面保证守恒、移动界面用 `correctMeshPhi`；文献有 RBF 鬼胞通量重构（界面无虚假声波）与 Overset-vs-AMI 对比（Overset 宽带噪声更差），见第 14 节。
10. **2026-11-26 AMI 权重参数可消除性**：权重误差在通量层面、先于线性求解器，`fvSolution`/`fvSchemes` 只能压低响应（1–3 dB），`cleanFreq` 是内存清理不是滤波；唯一有效是改界面几何或给声学提取加 notch，见第 15 节。
11. **2026-11-29 poly_v4 / NCC 定量闭环**：多面体界面把权重误差压到 0.47 %、7.3 kHz 伪音降 36 dB；整机迁到 OF-14 + NCC 后总级降 30.5 dB、7.3 kHz 降 50 dB，整机只比风扇单独高 2.5 dB。见第 16 节。
12. **2026-12-01 全案例复盘与最有效方法**：对 `shared` 下 46 个条目、约 30 个算例做统一口径复算，给出伪噪声五类判别、按收益排序的治理措施（NCC −28.6 dB、多面体界面 −16.8 dB、法向 −27.5 dB 低频、CD4 −9.4 dB@20–50 k）、四步流程与六条验收；并更正 `useWallVelocity` 为 no-op。见第 17 节。

> 注意：性能节的绝对时间来自最初的 Windows 8 rank 运行；法向节的 OAP 数据来自 Linux 48 rank 的 `openfoam_fwh_m4_all`（旧库）和 `openfoam_fwh_m4_all_m1`（新库）运行；第 9 节另用 `openfoam_fwh_m4`（叶轮单独）作基线。几套数据的网格、进程数和时间步不同，**不要直接混用绝对时间**。第 9 节的比较统一用 `0.03–0.0529 s` 公共窗口；旧数据已停止在 `0.05291 s`，新数据仍在运行。
>
> 2026-12-07 补充：生产在线耦合算例（48 rank、9 M cells、Δt=6.944e-6）中
> FWH 两个对象合计 0.3 s/步，占单步 26.4 s 的 1.1%，**不构成该算例的瓶颈**；
> 详见 [docs/performance-fwh-2026-12-07.md](docs/performance-fwh-2026-12-07.md)。
>
> 2026-12-08 另立第 18 节，不改上文：同一次作业的带宽、AMI 分布与网格编号见
> [docs/performance-hw-2026-12-08.md](docs/performance-hw-2026-12-08.md)。


---

## 目录

- [0. 结论摘要](#0-结论摘要)
- [1. 算例、版本与记号](#1-算例版本与记号)
- [2. 性能分析（最初 v2412）](#2-性能分析最初-v2412)
- [3. 性能修改（已合入）](#3-性能修改已合入)
- [4. 正确性修改（已合入）](#4-正确性修改已合入)
- [5. patch 表面法向定向（本次修复，重点）](#5-patch-表面法向定向本次修复重点)
- [6. 修改清单](#6-修改清单)
- [7. 验证与复现](#7-验证与复现)
- [8. 阶段性结论](#8-阶段性结论)
- [9. 实测复核与信息融合（2026-11-17）](#9-实测复核与信息融合2026-11-17)
- [10. 时间/空间格式与高频数值噪声（2026-11-18）](#10-时间空间格式与高频数值噪声2026-11-18)
- [11. 叶轮 FW-H 后处理（2026-11-18）](#11-叶轮-fw-h-后处理2026-11-18)
- [12. AMI 伪声：7.3 kHz 峰的真实来源（2026-11-23）](#12-ami-伪声73-khz-峰的真实来源2026-11-23)
- [13. 消除 AMI 旋转数值噪声的建议（2026-11-25）](#13-消除-ami-旋转数值噪声的建议2026-11-25)
- [14. AMI / NCC 旋转噪声：官方文档与文献调研（2026-11-26）](#14-ami--ncc-旋转噪声官方文档与文献调研2026-11-26)
- [15. AMI 权重参数的影响与可消除性（2026-11-26）](#15-ami-权重参数的影响与可消除性2026-11-26)
- [16. poly_v4、NCC 迁移与家族定量对比（2026-11-27 → 11-29）](#16-poly_v4ncc-迁移与家族定量对比2026-11-27--11-29)
- [17. 全案例复盘：libAcoustics 计算 SPL 的数值伪噪声与最有效方法（2026-12-01）](#17-全案例复盘libacoustics-计算-spl-的数值伪噪声与最有效方法2026-12-01)
- [18. 在线耦合作业硬件利用率刷新（2026-12-08）](#18-在线耦合作业硬件利用率刷新2026-12-08)

---

## 0. 结论摘要

### 0.1 性能

最初 `v2412` 每步约 **98 分钟**，其中流动约 2–3 分钟，其余在 Farassat 1A 探针。主因是 `AcousticAnalogy::tdPrimitive::dot` 在每个面上调用 `List::resize`，而 `List` 没有容量预留，长度每变 1 就重新分配并搬移整张表。一个面上的代价是面数的平方；rank 3 的 `laptop_wall` 面数最多，临界路径约 95 分钟。按当时步长跑到 `endTime = 0.1` 约需 **36 年**。

修改后：导数历史一次分配；每个源面只采样一次；Farassat 改为每麦克风一条观测时间网格；`gatherAndMerge` 移出积分路径；`p'` 写各面之和。声学开销降到流动以下，内存从按面历史（rank 3 约 280 GB/对象）降到每麦克风一条信号（数 MB 量级）。

### 0.2 正确性

已合入的修正包括：

- `Cf0` 每个采样步都更新，面速度是**一个 `deltaT` 的位移**，不再是 `t = 0` 以来的总位移；
- 多个积分面时，`acousticData` 中的 `p'` 是**各面之和**，不再只保留最后一个面；
- `sampledPatch` 表面法向直接用 `-Sf`，不再使用质心启发式（本次新增）。

### 0.3 本次法向修复

`laptop_wall` 由 7 个 wall patch 组成，合计是**闭合面**（`Σ Sf = 0`）。正确的 FW-H 法向是 patch 法向的反方向 `-Sf`（patch 的 `Sf` 从流体指向固体，FW-H 的 `n` 从固体指向流体）。

原代码用

```cpp
Cs = gSum(Cf)/N;
if (((Cf - Cs) & n) > 0)  n 不翻;
else                      n 翻;
```

对 `laptop_wall`：**85.5% 的面没有被翻转**，仍指向固体；只有 14.5% 被翻。结果

```text
Σ n_heur dS = 0.0224 m²      （应为 0）
Σ (-Sf) dS  = 0
```

其中 `air_to_Cover` 单独贡献了 `ΣSf_y = +0.01759 m²`，而启发式几乎原样保留了这个符号（正确应为 `-0.01759`）。cover 占壁面面积的 **73%**，是误差的主要来源。

运行数据（`openfoam_fwh_m4_all`，旧库，0.014–0.0164 s 窗口）：

| 量 | wall | impeller1 | impeller2 | 叶轮之和 |
|---|---:|---:|---:|---:|
| OAP RMS / Pa | **0.197** | 0.022 | 0.019 | 0.059 |
| 5–20 kHz RMS / Pa | **0.193** | 0.010 | 0.011 | 0.014 |
| 均值 / Pa | -0.051 | — | — | +0.044 |

总 `p'` RMS 从叶轮单独的 **0.0595 Pa** 增到 **0.194 Pa**（约 **+10.3 dB**）；5–20 kHz 约 **+23 dB**（相对叶轮之和；相对单个叶轮约 +25 dB）。wall 与叶轮的相关系数只有 **-0.007**，说明它不是叶轮力的物理反作用，而是壁面压力被错误法向积分出来的独立信号。

修复：`fwhFormulation::updateNormals()` 对 `isA<sampledPatch>` 的表面直接使用 `-Sf/|Sf|`；其他表面（STL/sampledSurface）保留质心启发式。叶轮是封闭凸体，原启发式本来就翻对了 99.8%，修复后仍用 `-Sf`，结果不变。

> **2026-11-17 实测修正（要点）**：上表的 0.197/0.193 Pa 和“独立信号”描述来自旧库的 **0.014–0.0164 s 早期窗口**，不能代表稳态。公共窗口 `0.03–0.0529 s` 下，旧 wall OAP 均值 `−0.1915 Pa`、AC RMS `0.1868 Pa`；新库 `−0.0765 / 0.1835 Pa`。法向修复使 wall 20–200 Hz 从 `0.0133` 降到 `0.0013 Pa`（−20.2 dB），但 5–20 kHz 从 `0.1440` 到 `0.1449 Pa`（+0.05 dB）几乎不变；总 OASPL `77.46→76.88 dB`，5–20 kHz `77.40→76.87 dB`，仍比叶轮单独高约 19 dB。旧/新总声压相关系数 `−0.58`，说明壁面项主要是“反号”而不是“消失”。完整数据、能量预算和机理见第 9 节。结论：法向错误只解释低频/直流；5–20 kHz 的 wall 项是壁面压力载荷本身。

### 0.4 伪噪声治理的排序（2026-12-01）

> 统一口径复算（Hann/PSD/1 m 归一；240 Hz 伪音带）。完整证据、全部算例清单和复现脚本见第 17 节。

| 排名 | 措施 | 实测收益 | 代价 |
|---|---|---|---|
| **1** | **NCC（OF-14）替换 quad `cyclicAMI`** | OASPL 61.6→33.0（**−28.6 dB**）；7.3 k 57.5→11.6（**−45.9 dB**） | 换分支、22 s/步、projected fraction 需监控 |
| **2** | **多面体/高质量界面 AMI** | 同几何 OASPL 45.5→28.7（**−16.8 dB**）；7.3 k 40.5→5.9（**−34.6 dB**） | 重做界面网格 |
| **3** | **面法向用 `-Sf`** | 20–200 Hz 57.2→29.7（**−27.5 dB**）；OASPL −0.6 dB | 已合入 |
| **4** | **BDF2 → CD4/SG 微分** | 20–50 k **−9.4 dB**；OASPL −2.0 dB | 改库/后处理 |
| **5** | 保守加权 + Hermite 沉积 | 20 k 精度 +1.1 dB；**不降噪** | 改库 |
| **6** | 低通 / notch | 只压/剔除，不消除；低通会误伤 6/8 k BPF | 需权重阶次证据 |

**一句话**：最有效的不是“在 libAcoustics 里滤波或调参”，而是“换掉产生伪压的界面 + 用单闭面、远场 observer 正确提取”。
libAcoustics 能把 `p` 里的伪压忠实积分成远场声压，但不能无中生有，也不能把已进入 `p` 的伪压还原。

如果只能做一件事：能改网格就把界面改成叶尖外圆柱面（或复刻 poly_v4，伪音 −33…−35 dB）；能换分支就上 NCC（−42…−50 dB）；只能改库就做 `-Sf` + CD4 + 单闭面远场（20–50 k −9 dB，但 7.3 k 不动）。

---

## 1. 算例、版本与记号

### 1.1 版本

| 项目 | 值 |
|---|---|
| 分支 | `v2412` |
| 最初基准 | `04f8a7a` |
| 当前分支头（修改前） | `72eea13` |
| 求解器 | OpenFOAM v2412 `pimpleFoam -parallel` |
| 公式 | `Farassat1AFormulation` |

### 1.2 算例

**性能算例（Windows，8 rank）**

- 流动：`openfoam`（无声学）
- 流动加声学：`openfoam_fwh`
- 8 进程，`maxCo 0.6`，稳定后 `deltaT ≈ 5.13×10⁻⁷ s`
- 声学对象：`FwhImpellers`（`fixedResponseDelay false`）、`FwhImpellersFixedDelay`（`fixedResponseDelay true`）

**法向算例（Linux，48 rank）**

- 路径：`/home/ubuntu/shared/openfoam_fwh_m4_all`
- 网格：约 6.11 M cells、20.13 M faces
- 声源面：`laptop_wall` + 两个叶轮，共 804,532 面
- 声学对象：`FwhImpellers`、`FwhImpellersFixedDelay`、`FwhImpellersFixedDelay2`
- 观测点：`mic`，位置 `(0.0062 0.1 0.2)`
- 数据快照：旧库停止在 `0.05291 s`；新库 `_m1` 仍在运行，2026-11-17 23:52 已到 `0.06247 s`。第 9 节用两者公共的 `0.03–0.0529 s` 稳态窗口；§5.1 的 `0.014–0.0164 s` 只是早期快照

### 1.3 源面规模

| 面 | 面数 | 面积 / m² |
|---|---:|---:|
| `laptop_wall`（7 个 patch） | 576,666 | 0.19942 |
| `PartSurface_impeller1` | 113,933 | 0.003397 |
| `PartSurface_impeller2` | 113,933 | 0.003397 |
| 合计 | 804,532 | 0.20622 |

`laptop_wall` 的面数占 72%，面积是两个叶轮合计的约 29 倍。AMI 与 `open` 不在声源面上。

---

## 2. 性能分析（最初 v2412）

### 2.1 计时

- 第一步流动结束时 `ExecutionTime = 200.7 s`，此时还没有声学输出。
- 其后每步 `ExecutionTime` 间隔为 5792–5956 s，13 步平均 **5877 s**。
- 日志末尾停在第二个对象的 `Starting acoustics probe`，墙钟约 76598 s，约 13 步、21 小时。
- `endTime = 0.1`，步数约 `0.1 / 5.13e-7 ≈ 1.95×10⁵`；按 5877 s/步，总时间约 `1.15×10⁹ s`，约 36 年。

v2412 在每个时间步开头调用声学：`Time::run()` → `functionObjectList::execute()` 对每个 function object 先 `execute()` 再 `write()`。`FfowcsWilliamsHawkings::execute()` 为空，采样在 `AcousticAnalogy::write()` → `correct()`。因此日志顺序是：上一步流动的 `ExecutionTime`，然后 `writing force and moment files` 与 `Starting acoustics probe`，然后才是下一步的 Courant 数和 `Time =`。一步的 5877 s 等于本步声学探针加上本步流动；流动约 150–200 s，探针约 5700 s。

两个函数对象各跑一遍。每遍 18 行 `OAP`，即 6 个麦克风 × 3 个源面。日志里 `p' = 0` 是因为物理时间仍在约 `10⁻⁵ s`，而面到麦克风的传播时间 `R/c0` 为数毫秒；`valueAt` 在到达时间之前返回 0，但这个零结果仍然走完全部分配。

### 2.2 核心瓶颈：每个面重新分配整张导数表

时间导数在 `AcousticAnalogy::tdPrimitive::dot`（`Sources/lib/analogies/AcousticAnalogy/AcousticAnalogy.H`）。`old_`、`oldOld_` 是 `List<T>`，没有容量。`controlDict` 中 `adjustTimeStep yes`，`Farassat1AFormulation::initialize` 对每个麦克风、每个面调用 `setTimeStepVariable(true)`。于是每个面都走进：

```cpp
if ((oldOld_.size() <= idx) || (varTimeStep_))
{
    dvdt = (new_[idx] - old_[idx]) / deltat_;
    oldOld_.resize(idx + 1);
    ...
}
```

面循环下标为 `0, 1, 2, …, N-1`。某步第一次调用时表长为 `N`，`resize(1)` 把它缩成 1，之后每个面再长 1。OpenFOAM v2412 的 `List::doResize`（`src/OpenFOAM/containers/Lists/List/List.C`）在长度变化时始终：

```cpp
T* old = this->v_;
this->size_ = len;
this->v_ = new T[len];
std::move(old, (old + overlap), this->v_);
delete[] old;
```

`new T[len]` 会默认构造全部元素。一个面上的分配次数是 `1+2+…+N ≈ N²/2`。

`calculateAcousticPressure` 对每个面调用三次 `dot`：`Un_`（标量）、`L_`（矢量）、`M_`（矢量）。这三份量不依赖麦克风，存储却是 `List<List<tdPrimitive>>`，下标为 `[iObs][iSurf]`，6 个麦克风各算各存一遍。两个函数对象再乘 2。

第一步走的是 `old_.resize` 的同样路径（`old_` 从空表逐面长到 `N`）。之后每步因为 `varTimeStep_` 为真，走 `oldOld_.resize`。所以从第 2 步起步长就平坦，与历史长度无关；这和日志里 5792–5956 s 的稳定间隔一致。

数量级（rank 3 上 `laptop_wall` 的 189609 个面，一个麦克风，一个 24 字节矢量）：

```text
189609 × 189610 / 2 × 24 ≈ 400 GB 的分配、搬移和释放
```

两个矢量场约 800 GB，标量 `Un_` 再约 140 GB。6 个麦克风 × 两个函数对象之后，临界路径上是数 TB 的 `malloc` / 搬移 / `free`。Farassat 1A 每个面只有几十次浮点运算，被分配淹没。有效内存流量若按约 2 GB/s（大量小块分配，到不了带宽峰值），这一项就是大约一小时量级，与实测约 95 分钟的探针时间相符。

### 2.3 并行与负载

声压积分使用各 rank 的局部面，再对两个标量求和：

```cpp
reduce(intDotQdS_.value(iObs), sumOp<scalar>());
reduce(intFdS_.value(iObs), sumOp<scalar>());
```

调用在 `FfowcsWilliamsHawkings::correct` 里，顺序是每个麦克风、每个源面各一次。面与面之间全体同步。归约本身只有一个 `scalar`，时间可忽略；等待的是最慢的 rank。

scotch 平衡的是单元。源面分布（各 `processor*/constant/polyMesh/boundary` 的 `nFaces`，8 rank）：

| rank | laptop_wall | impeller1 | impeller2 |
|---:|---:|---:|---:|
| 0 | 81305 | 0 | 0 |
| 1 | 158701 | 0 | 0 |
| 2 | 95367 | 0 | 0 |
| 3 | 189609 | 0 | 0 |
| 4 | 32630 | 0 | 46711 |
| 5 | 0 | 0 | 67222 |
| 6 | 19054 | 49434 | 0 |
| 7 | 0 | 64499 | 0 |

`laptop_wall` 的平方工作量正比于 `Σ Nᵢ² ≈ 7.83×10¹⁰`。rank 3 一项 `189609² ≈ 3.60×10¹⁰`，占 46%。单核做完全部 576666 个面是 `3.33×10¹¹`，8 核在这张面上的加速比约 **4.3**，效率约一半。rank 5 和 rank 7 在这张面上没有面，整个壳体阶段都在等。

叶轮只落在两个 rank 上（impeller1 在 6 和 7，impeller2 在 4 和 5），而且排在 `laptop_wall` 之前。三个面之间有 `reduce`，叶轮时间和壳体时间相加，不能重叠。临界路径上，叶轮的 `N²` 约为壳体的四分之一，壳体约占八成。

没有按麦克风或按面的线程并行；麦克风循环在 rank 内部串行。

`nonUniformSurfaceMotion true` 使每步 `expire()` 再 `update()`，并对三个面调用 `PatchTools::gatherAndMerge`。合并结果只写入 `mergeList_`；声压使用的是局部 `surf.Sf()`、`surf.Cf()`，这次聚集不进入积分，但每步所有 rank 都参加通信。`update()` 里还有每个麦克风一次 `reduce(rMax)` / `reduce(rMin)`，以及每个面一次 `gSum(Cf)`，相对平方分配是次要开销。

`correct()` 把 `surfaceVelocity`、`surfaceDensity`、`surfacePressure` 放在麦克风循环内部。采样结果与麦克风无关，每个面仍采样 6 次，并且每次 `interpolation<Type>::New("cell", ...)`。`interpolate false`，采样只是从边界取值。这一项是数十秒量级，不是 5700 秒的来源。

### 2.4 平方项去掉之后的内存墙

每个麦克风、每个面、厚度项 `qds_` 和载荷项 `fds_` 各存一对 `DynamicList<scalar>`（时间与数值），类型为 `List<List<List<Pair<DynamicList<scalar>>>>>`，下标 `[iObs][iSurf][iFace]`。

`fixedResponseDelay false` 时，过期时间为 `ct - tauMax`，`tauMax = R_max / c0`。麦克风在壳体包络外约 0.5 m，最远距离大约 0.5–1.5 m，`c0 = 343`，窗口约 3–4 ms。除以 `5.13×10⁻⁷` s，大约 6000–8000 个样本。

`fixedResponseDelay true` 时，过期时间为 `ct - (tauMax - tauMin + responseDelay)`，`responseDelay = 0.01`。窗口至少再增加 `0.01 / 5.13e-7 ≈ 2×10⁴` 个样本。

`cleanFreq 100` 每 100 步调用 `clearExpiredData` → `findExpiredIndex` → `getNewPointData`。它只删窗口之外的样本，并把剩余历史整表拷贝出来；窗口长度不变。

rank 3、189609 个面、6 个麦克风、4 条双精度序列：

```text
189609 × 6 × 4 × 8 × K ≈ 3.64×10⁷ × K 字节
```

`K ≈ 7800` 时一个函数对象约 280 GB。两个对象再翻倍，而且这只是一个 rank。窗口填满之前进程会先耗尽内存。`valueAt` 对每个面从头二分，历史变长后是 `N log K`，相对平方分配仍然很小。

在信号到达之前（约 `R_min/c0 ≈ 1.5` ms，约 3000 步），`valueAt` 一直返回 0。按当时速度，这 3000 步的零结果就要大约半年。

### 2.5 调用链

```text
Time::run()
  functionObjectList::execute()
    AcousticAnalogy::write()          // 每步都进
      forces::write()                 // "writing force and moment files"
      correct()                       // "Starting acoustics probe"
        expire(); update()            // 动网格：重算 Cf，gatherAndMerge
        vS = (Cf - Cf0) / dt
        fwhFormulation::update()      // 重算 robs、法向、tobs
        for iObs
          for iSurf
            sample U, rho, p          // 与 iObs 无关，仍在循环内
            Farassat1AFormulation::observerAcousticPressure
              calculateAcousticPressure   // dot() → List::resize，O(N²)
              valueAt(qds), valueAt(fds)  // 二分历史
              reduce 两个 scalar
        clearExpiredData()            // 每 cleanFreq 步
```

相关文件：

| 文件 | 作用 |
|---|---|
| `Sources/lib/analogies/AcousticAnalogy/AcousticAnalogy.H` | `tdPrimitive::dot`，平方分配 |
| `Sources/lib/analogies/AcousticAnalogy/AcousticAnalogy.C` | `write()`，每步进入 `correct()` |
| `Sources/lib/analogies/FfowcsWilliamsHawkings/FfowcsWilliamsHawkings.C` | 采样循环、`gatherAndMerge` |
| `Sources/lib/analogies/FfowcsWilliamsHawkings/Farassat1AFormulation.C` | 1A 积分与 `reduce` |
| `Sources/lib/analogies/FfowcsWilliamsHawkings/fwhFormulation.C` | `valueAt`、历史裁剪、距离与法向 |
| `src/OpenFOAM/containers/Lists/List/List.C` | `doResize` 每次整表分配 |

---

## 3. 性能修改（已合入）

### 3.1 导数历史一次分配

`adjustTimeStep yes` 让每个面都执行 `oldOld_.resize(idx+1)`。`List::doResize` 没有容量，长度从 `N` 缩到 1 再逐面长回去，一个面的代价是 `N²/2` 次分配和搬移。rank 3 的 `laptop_wall` 有 189609 个面，再乘 6 个麦克风和两个函数对象，就是现在这约 95 分钟。

`resize()` 里一次配齐三张表，`dot()` 里只改元素；变步长仍用一阶差商，固定步长仍用原来的三点公式，数值与慢路径一致。

```cpp
void resize(const label n)
{
    new_.resize(n);
    old_.resize(n);
    oldOld_.resize(n);
}

T dot(const scalar newt, const label idx)
{
    if (newt > prevt_)
    {
        deltat_ = newt - prevt_;
        prevt_ = newt;
    }

    T dvdt;
    if (!haveOld_)
    {
        dvdt = new_[idx] / deltat_;
    }
    else if (varTimeStep_ || !haveOldOld_)
    {
        dvdt = (new_[idx] - old_[idx]) / deltat_;
    }
    else
    {
        dvdt = (3.0*new_[idx] - 4.0*old_[idx] + oldOld_[idx])
              / (2.0*deltat_);
    }

    oldOld_[idx] = old_[idx];
    old_[idx] = new_[idx];

    if (idx == new_.size() - 1)
    {
        if (haveOld_) haveOldOld_ = true;
        haveOld_ = true;
    }
    return dvdt;
}
```

`haveOld_`、`haveOldOld_` 初始为 false；面数变化时在 `resize()` 里清掉这两个标志。改动只在 `AcousticAnalogy.H` 的 `tdPrimitive`，重编 `libAcoustics.dll`/`libAcoustics.so` 后两个函数对象一起生效。

这一步之后，导数循环从数 TB 的分配变成约 `10⁸` 次浮点运算，rank 3 上不到 1 秒；一步时间回到流动的约 150–200 秒，再加上仍在的线性声学开销。

### 3.2 采样、归约与 `gatherAndMerge`

平方项消失后，这些是声学里还能看见的部分：

- `L_`、`M_`、`Un_` 与麦克风无关，却按 6 个麦克风各存各算。现在每个源面只留一份 `tdPrimitive`。
- `surfaceVelocity`、`surfaceDensity`、`surfacePressure` 原来放在麦克风循环里面，每个面采样 6 次。现在提到 `iObs` 循环外，每个面采样一次。
- `nonUniformSurfaceMotion` 原来每步对三个面做 `PatchTools::gatherAndMerge`，结果只进 `mergeList_`，积分用的是本地 `Sf()`、`Cf()`。现在积分路径上不再做这次聚集。
- Farassat 的 `p'` 写各面之和；日志里每个面的 `OAP` 仍单独打印。

### 3.3 Farassat 改为每麦克风一条观测时间网格

每个麦克风、每个面、厚度项和载荷项原来各有一条 `DynamicList`。保留窗口约 `R/c0`，以 `deltaT ≈ 5.13×10⁻⁷` 计是 6000–8000 个样本；`fixedResponseDelay` 还要加上 `responseDelay 0.01`。rank 3 上一个函数对象窗口填满时约 280 GB，两个对象再翻倍；只修 `resize` 的话，跑几千步后会先耗尽内存。

延迟时刻的面积分对时间插值是线性运算，可以把每个面的贡献直接散到该麦克风的到达时刻上，不必保存每个面的历史。每个麦克风一条公共时间轴，长度约 `(endTime + R_max/c0) / dt_ac`。`endTime = 0.1`、声学步长 `10⁻⁵ s` 时，6 个麦克风一共几 MB。各 rank 先在本地累加，再对这条短数组做一次求和。`valueAt` 的逐面二分和 `getNewPointData` 的整表拷贝随之消失。

到达时刻 `t + R/c0` 落在两个相邻声学时刻之间时，按线性权重分到这两个点上；这与原来「先对每个面插值再求和」是同一种线性插值，结果不会逐位相同。

### 3.4 预期

| 措施 | 一步时间 | 能否跑到 0.1 s |
|---|---|---|
| 现状（最初 v2412） | 约 5900 s | 不能，约 36 年，且内存会先满 |
| 关闭 `adjustTimeStep` | 前两步仍约 5900 s，之后降到数分钟 | 不能，历史内存仍在 |
| 修好 `resize`，并去掉重复采样和 `gatherAndMerge` | 约 3–4 分钟，由流动决定 | 不能，数千步后内存满 |
| 再改成麦克风信号累加 | 仍约 3–4 分钟 | 能，声学内存为数 MB |
| 再把 `probeFrequency` 提到 20、只留一个函数对象 | 流动时间不变，声学按倍数下降 | 能 |

算例侧的 `probeFrequency`、函数对象个数和 `laptop_wall` 仍由算例字典决定，库没有改这些默认值。可选关键字 `acousticDeltaT` 为 0 时，Farassat 输出网格采用第一次声学采样的 `deltaT`。

---

## 4. 正确性修改（已合入）

### 4.1 面速度：一个 `deltaT` 的位移

`nonUniformSurfaceMotion` 使用

```text
vS = (当前面心 - Cf0) / deltaT
```

最初 `Cf0` 只在跳过声学采样的那些步里更新（`probeI % probeFrequency != 0`）。`probeFrequency` 为 1 时没有跳过的步，`Cf0` 停在初始化时的位置，也就是 `t = 0`。第一步的位移还是一个 `deltaT`；从第二步起，分子变成从初始位置到现在的总位移，除数仍是一个 `deltaT`。这个速度不是表面在该步的运动速度。

叶轮转速约 `628 rad/s`。总位移随时间增大后，虚假马赫数会穿过 1；Farassat 的 `1/(1-Mr)` 随之发散。`openfoam_fwh_m3`（`adjustTimeStep no`，`deltaT = 1e-5`）里可以看到：到 `t = 0.005` 最大 Courant 数仍约 5，静止的 `laptop_wall` 声压停留在数帕到约 20 Pa，两个叶轮从 `t ≈ 0.0019` 的 1 Pa 量级在 `t = 0.00219` 升到 `1e7`–`1e10`，随后到 `1e17`。

修复：每次采样之后把 `Cf0` 写成当前面心；采样窗口之外网格仍在运动时也更新 `Cf0`。这样面速度就是这一个时间步的位移，不再是 `t = 0` 以来的总位移。

### 4.2 多个积分面：`p'` 写各面之和

`SoundObserver::apressure(scalar)` 会覆盖该麦克风当前的 `p'`。最初的 `correct()` 在每个源面里都调用它，因此 `acousticData` 里的 `p'` 只剩循环中的最后一个面。日志里的逐面 `OAP` 仍是各面自己的值；FW-H 要求的是全部积分面上的和。

修复：Farassat 1A 在 `correct()` 结束时把各面的 `OAP` 求和后写入 `apressure`；GT 仍按原来的逐面 `valueAt` 求和。日志里每个面的 `OAP` 仍单独打印。

### 4.3 Windows/GCC 7 兼容

Windows 上的 OpenFOAM 自带 GCC 7 的 `libstdc++`，没有 GCC 13 MinGW 从 `<iostream>` 引用的 `std::ios_base_library_init`。`mingwStdCompat.C` 在本库内提供该符号，只为让 DLL 能被加载，不参与声压计算。

### 4.4 与最初算法的差异

- 厚度项和载荷项仍是原来的 Farassat 1A，查询时刻仍是 `ct + deltaT×1e-6`。
- 导数仍是第一步 `新值/deltaT`，变步长一阶差分，定步长从第三步起 BDF2；每个面只推进一次。
- 最初每个面保存整段 `(时间, q)` 和 `(时间, f)`，读声压时在查询时刻对每个面线性插值再求和。现在把 `q+f` 涂到间距为 `acousticDeltaT` 的均匀时间网格上再读取。网格步长等于流动步长、查询落在节点上时，节点值等于各面线性插值之和；查询比节点晚 `deltaT×1e-6`，带进相邻节点的比例是 `1e-6`。网格比流动步长粗时，输出信号的时间分辨率低于最初的逐面历史。
- 结果文件中的 `p'` 现在是各面之和；日志里每个面的 `OAP` 仍单独打印。
- 每次采样之后把 `Cf0` 写成当前面心；采样窗口之外也更新，避免窗口开始后的第一步把多步位移除以一个 `deltaT`。
- `PatchTools::gatherAndMerge` 已从积分路径去掉；积分本来就用本进程上的面，再对声压标量做 `reduce`。
- 体积四极子项最初的库就没有，这次也没有加。

---

## 5. patch 表面法向定向（本次修复，重点）

### 5.1 现象：加入 `laptop_wall` 后总声压增大很多

`openfoam_fwh_m4_all` 在 `system/fwhControl` 中把 7 个静态壁面合成 `laptop_wall`，与两个叶轮一起作为 Farassat 1A 的源面：

```foam
laptop_wall
{
    type            patch;
    patches
    (
        air_to_case2
        air_to_case1
        air_to_Cover
        air_to_fin_1
        air_to_fin_2
        air_to_CPU
        air_to_Cu_block
    );
    interpolate     false;
}
```

从数据上看，wall 的贡献远大于理论预期。下表是 **0.014–0.0164 s 的早期快照**；wall 的均值随时间漂移，稳态窗口（0.03–0.0529 s）的数值不同（旧库 wall RMS `0.2675 Pa`、均值 `−0.1915 Pa`）。新旧对比必须以同一窗口为准，见 §9.1。

| 量 | wall | impeller1 | impeller2 | 叶轮之和 |
|---|---:|---:|---:|---:|
| 面积 / m² | 0.19942 | 0.003397 | 0.003397 | 0.006794 |
| OAP RMS（0.014–0.0164 s）/ Pa | **0.197** | 0.022 | 0.019 | 0.059 |
| 5–20 kHz RMS / Pa | **0.193** | 0.010 | 0.011 | 0.014 |
| OAP 均值 / Pa | -0.051 | — | — | +0.044 |

- 总 `p'` RMS：加 wall **0.194 Pa**，叶轮单独 **0.0595 Pa**，约 **+10.3 dB**。
- 5–20 kHz：约 **+23 dB**（相对叶轮之和；相对单个叶轮约 +25 dB）。
- wall 与叶轮 OAP 的相关系数 **−0.007**（早期窗口），说明 wall 不是叶轮力的反作用，而是一个独立的宽频信号；稳态窗口仍是 −0.04 量级（§9.4.2）。
- 在相同时间窗内，两个算例的叶轮 OAP 完全一致（0.0590 vs 0.0595，均值都是 0.0442），所以增量全部来自 wall。

此外，wall 的均值随 `responseDelay` 变化很大：

| 对象 | wall 均值 / Pa |
|---|---:|
| `FwhImpellers`（无延迟） | -0.051 |
| `FwhImpellersFixedDelay`（0.01 s） | **-0.576** |
| `FwhImpellersFixedDelay2`（0.002 s） | -0.066 |

同一个壁面、同一个流场，只改延迟参数，早期直流量就差 10 倍；这说明绝对压力/稳态载荷被积分了，不是物理声压。到 0.03 s 后，三者的 wall 均值收敛到 −0.14…−0.19 Pa（旧）/ −0.075 Pa（新），早期 10 倍差异主要来自启动段和 `tauMin` 时基（§9.4）。

### 5.2 源码路径：质心启发式

法向在 `fwhFormulation::initialize()` 和 `fwhFormulation::update()` 中计算（修改前）：

```cpp
//calculate normals
List<vector> Cs(fwh_.controlSurfaces_.size());
ni_.resize(fwh_.controlSurfaces_.size());
nl_.resize(fwh_.controlSurfaces_.size());
forAll(ni_, iSurf)
{
    const vectorField& Sf = fwh_.controlSurfaces_[iSurf].Sf();
    const vectorField& Cf = fwh_.controlSurfaces_[iSurf].Cf();
    ni_[iSurf].resize(Cf.size());
    nl_[iSurf].resize(Cf.size());
    Cs[iSurf] = gSum(Cf);
    scalar surfSize = scalar(Cf.size());
    reduce(surfSize, sumOp<scalar>());
    Cs[iSurf] /= surfSize;

    scalar magSf = 0.0;
    forAll(ni_[iSurf], iFace)
    {
        magSf = mag(Sf[iFace]);
        ni_[iSurf].value(iFace) = Sf[iFace]/magSf;

        if ( ((Cf[iFace] - Cs[iSurf]) & ni_[iSurf].value(iFace)) > 0 )
        {
            nl_[iSurf][iFace] = 1.0;
        }
        else
        {
            nl_[iSurf][iFace] = -1.0;
        }
        ni_[iSurf].value(iFace) *= nl_[iSurf][iFace];
    }
}
```

这个启发式假设：**表面围住固体，且 `Cs` 在固体内部**。对 `type patch` 的壁面，`Sf` 已经从流体指向固体，正确的 FW-H 法向就是：

```text
n = -Sf/|Sf|
```

根本不需要质心。

`Farassat1AFormulation::calculateAcousticPressure()` 直接使用这个 `n`：

```cpp
const vector n = ni_[iSurf].value(iFace);
...
L = Pf & n;
Un = U & n;
```

所以 85.5% 的面 `n` 反了，`L = p n` 和 `Un = U n` 也就反了；闭合壁面本该相消的压力积分被破坏。

### 5.3 几何验证

用 `constant/polyMesh` 的 `points`、`faces`、`boundary` 直接计算每个 patch 的 `Cf`、`Sf`、面积和启发式翻转比例（`Sf` 为从流体指向固体的 patch 法向）：

| patch | 面积 / m² | `ΣSf_y` | `Σn_heur_y` | 正确 `-ΣSf_y` | 未翻转（`flip+`） |
|---|---:|---:|---:|---:|---:|
| `air_to_Cover` | **0.14545** | +0.01759 | **+0.01759** | **-0.01759** | 44.0% |
| `air_to_case1` | 0.01651 | -0.00640 | +0.00187 | +0.00640 | 95.8% |
| `air_to_case2` | 0.01651 | -0.00640 | +0.00204 | +0.00640 | 95.8% |
| `air_to_fin_1` | 0.00930 | -0.00135 | +0.00135 | +0.00135 | 52.9% |
| `air_to_fin_2` | 0.00930 | -0.00135 | +0.00135 | +0.00135 | 52.8% |
| `air_to_CPU` | 0.00105 | 小 | 小 | 小 | 89.5% |
| `air_to_Cu_block` | 0.00131 | 小 | 小 | 小 | 81.4% |
| **wall 合计** | **0.19942** | **0**（闭合） | **+0.0224** | **0** | **85.5%** |

关键结论：

1. **7 个 patch 合计是闭合面**：`Σ Sf = 0`（数值上 ~1e-14）。
2. **正确法向 `-Sf` 的和严格为 0**，闭合面的一致性成立。
3. **启发式的 `Σ n dS = 0.0224 m²`**，是 wall 面积的 11%；闭合面的正确法向必须满足 `Σ n dS = 0`，所以这个法向场**数学上不闭合**。
4. `air_to_Cover` 的 `ΣSf_y = +0.01759 m²`，启发式几乎原样保留（`+0.01759`），正确应为 `-0.01759`；cover 占 wall 面积的 **73%**，是误差的主要来源。
5. 叶轮：`flip+` 只有 0.17%，`Σ n_heur dS ≈ 1.5e-6 m²`，是自洽的；所以叶轮结果看起来正常。

为什么质心会落在流体侧：`Cs` 用的是**未加权面心平均**。wall 的 576,666 个面中，两个 case patch 占 448,344 个（78%），但面积只有 0.033 m²；cover 只有 54,391 个面，却占 0.145 m²（73%）。面数加权使 `Cs` 落在两扇之间、靠近 cover 的流体侧（约 `(0.0062, -0.0039, 0.0731)`）。对大多数壁面，`(Cf - Cs)` 与 `Sf` 同向（都指向固体），启发式就不翻，法向指向固体内部；对凹面/背风面，符号又反过来，只有 14.5% 被翻。于是同一张闭合面上的法向一半对、一半错，`Σ n dS` 不为零。

### 5.4 为什么扇叶没有这个问题

两个叶轮各自是**封闭凸体**：`Sf` 从流体指向叶轮固体，`Cs` 在叶轮内部；`(Cf - Cs)` 从固体指向流体，与 `Sf` 反向，启发式翻成 `-Sf`，即从固体指向流体，正好是 FW-H 需要的外法向。几何检查也显示叶轮 `flip+` 只有 0.17%，`Σ n dS` 约 1e-6 m²。

所以问题不是“Farassat 公式错了”，而是**同一个启发式对“围住固体的凸面”有效，对“围住流体/非凸的壁面组”失效**。`laptop_wall` 是后者。

### 5.5 修复：patch 表面直接用 `-Sf`

修改 `Sources/lib/analogies/FfowcsWilliamsHawkings/fwhFormulation.C` 和 `.H`：

- 把法向计算抽成 `updateNormals()`；
- `initialize()` 和 `update()` 都调用它；
- 对 `isA<sampledPatch>(surf)` 的表面：

```cpp
const scalar magSf = mag(Sf[iFace]);
ni_[iSurf].value(iFace) = -Sf[iFace]/magSf;
nl_[iSurf][iFace] = -1.0;
```

- 对非 patch 表面（STL/sampledSurface）保留原来的质心启发式：

```cpp
vector Cs = gSum(Cf);
scalar surfSize = scalar(Cf.size());
reduce(surfSize, sumOp<scalar>());
Cs /= surfSize;

forAll(Cf, iFace)
{
    const scalar magSf = mag(Sf[iFace]);
    ni_[iSurf].value(iFace) = Sf[iFace]/magSf;
    nl_[iSurf][iFace] =
        (((Cf[iFace] - Cs) & ni_[iSurf].value(iFace)) > 0) ? 1.0 : -1.0;
    ni_[iSurf].value(iFace) *= nl_[iSurf][iFace];
}
```

这样：

- `laptop_wall` 的 7 个 patch 全部用 `-Sf`，`Σ n dS = 0`，闭合壁面的稳态/均匀压力分量相消；
- 两个叶轮也用 `-Sf`，和原启发式的结果一致（原来就翻对了 99.8%）；
- 只有非 patch 的 STL 表面继续用质心启发式。

**注意**：这里假设 `type patch` 选的是**固体壁面**。如果以后把 patch 当作可渗透面（例如风扇入口平面），`-Sf` 的方向会相反，需要另外加 `normalOrientation`/`permeable` 选项区分。当前库的 FW-H 用法（圆柱、叶轮、laptop_wall）都是固体壁面，因此先按固体壁面处理。

### 5.6 与 Cradle scFLOW 的差异

scFLOW 的壁面增量小，可能来自以下一项或多项，不能直接等同于“OpenFOAM 物理算错了”：

1. **法向处理**：scFLOW 用物面外法向（从固体指向流体），壁面载荷与叶片载荷反相抵消；修复前的库有 85.5% 壁面反了，变成相加（本次已修，见 §5.5；实测只改变了低频/直流，见 §9）。
2. **表面集**：scFLOW 的 FW-H 面是否包含 cover、内部 CPU/Cu block、fins？`laptop_wall` 的 cover 占 73% 面积；如果 scFLOW 只取风扇/壳体局部，增量自然小。
3. **封闭/可渗透面**：scFLOW 可能用包围风扇的封闭可渗透面，而不是所有固体壁面；自由场 1/r 积分对内部壁面也没有遮挡/反射，会高估。
4. **网格/湍流**：cover 的平均面尺度约 1.6 mm，case 约 0.27 mm，叶轮约 0.17 mm；cover 的网格最粗，5–20 kHz 的壁面压力脉动可能包含未解析的湍流/数值分量。当前算例的 max Courant 实测约 4.5–11（`adjustTimeStep no`，`deltaT = 1e-5`），也会放大高频噪声。

因此，先修法向，再和 scFLOW 对齐表面集、网格和 CFL，才有可比性。

### 5.7 仍建议的后续

法向修复是必要条件，但不一定能把 wall 降到“理论上的小量”，还需要：

> **验证后的状态（2026-11-17）**：下面第 1–4 条仍未做；第 5 条已完成——`_all_m1` 已用新库重跑。实测表明第 3、4 条是当前高频问题的首要候选，见 §9.7–9.8。

- **壁面压力去均值/用脉动量**：`surfacePressure` 只乘 `rho`、减 `pInf = 0`（`FfowcsWilliamsHawkings.C`），没有减时均。对闭合面且法向正确时，均匀分量会相消；非均匀稳态载荷仍可能产生直流。建议按面减时均，或直接采 `p'`。
- **`tauMin` 全局耦合**：`fwhFormulation::update()` 的 `rMin_/tauMin_` 对所有 `controlSurfaces_` 取最小值，`tobs = ct + R/c0 - (tauMin - responseDelay)`。加入 wall 后，wall 上离麦克风更近的面把 `tauMin` 拉小，所有叶轮面的 `tobs` 都变。这解释了 `FwhImpellersFixedDelay` 的叶轮 OAP 在早期从 1.06 变成 0.40——是时基变了，不是物理。建议按面/按 patch 取 `tauMin`，或先用 `FwhImpellers`（`fixedResponseDelay false`）做对比。
- **cover 网格/CFL**：法向修完后 5–20 kHz 壁面仍大（本次已确认，几乎没有下降），把 `deltaT` 降到约 `2e-6`（或开 `adjustTimeStep`、`maxCo 0.6`）复算一小段，确认高频分量是不是数值。
- **表面集对齐**：确认 scFLOW 是否包含 cover/内部壁面、是否用封闭可渗透面；否则“增量大小”不是同一口径。
- **旧 `_all` 运行**：它加载的是旧库，wall 项是错的；已用新库从 0 重跑为 `_all_m1`（2026-11-17，48 rank），第 9 节即其公共窗口结果。旧 `_all` 只保留作对照，不再作为最终结论。

---

## 6. 修改清单

### 6.1 按主题

**性能**

| 修改 | 位置 |
|---|---|
| `tdPrimitive` 一次分配导数历史，差分公式不变 | `AcousticAnalogy.H` |
| 每个源面只采样一次，`L`/`M`/`Un` 每步只推进一次 | `FfowcsWilliamsHawkings.C`、`Farassat1AFormulation.C` |
| 去掉积分路径上的 `gatherAndMerge` | `FfowcsWilliamsHawkings.C` |
| Farassat 改为观测时间网格，不再保存逐面 `qds_`/`fds_` | `Farassat1AFormulation.C`、`fwhFormulation.C` |
| 可选 `acousticDeltaT`，0 表示采用第一次采样的 `deltaT` | `FfowcsWilliamsHawkings.C` |
| Farassat 的 `p'` 写各面之和 | `FfowcsWilliamsHawkings.C` |
| 采样后更新 `Cf0`；采样窗口外也更新 | `FfowcsWilliamsHawkings.C`、`AcousticAnalogy.C` |
| 提供 `ios_base_library_init`，供 GCC 7 运行库加载 | `mingwStdCompat.C` |

**正确性（本次新增）**

| 修改 | 位置 |
|---|---|
| patch 表面法向直接用 `-Sf`，不再用质心启发式 | `fwhFormulation.C`、`fwhFormulation.H` |

### 6.2 按文件

| 文件 | 本次改动 |
|---|---|
| `Sources/lib/analogies/FfowcsWilliamsHawkings/fwhFormulation.H` | 新增 `updateNormals()` 声明 |
| `Sources/lib/analogies/FfowcsWilliamsHawkings/fwhFormulation.C` | 新增 `updateNormals()`；`initialize()`/`update()` 改为调用它；`sampledPatch` 用 `-Sf`；非 patch 保留质心 |
| `libAcoustics_analysis.md` | 本文：补充法向分析、几何验证、逐面 OAP、SPL/A 计权/相干性实测与信息融合，并按章节重排 |

### 6.3 未改动的部分

- Farassat 1A 的厚度项、载荷项、`1/(1-Mr)`、到达时间 `ct + R/c0`、除以 `4π` 不变。
- `fwhFormulation` 的 `tobs`/`tauMin` 逻辑不变（后续可单独改）。
- 算例字典不变；`laptop_wall` 仍是 7 个 patch 的 `type patch`。
- 体积四极子项仍未加。

---

## 7. 验证与复现

### 7.1 编译

```bash
source /home/ubuntu/programs/OpenFOAM-v2412/etc/bashrc
cd /home/ubuntu/programs/libAcoustics/Sources/lib
wmake -j 8
```

本次为了不打断正在运行的 48 rank 算例（它仍映射着旧的 `libAcoustics.so`），把 `Make/files` 临时改成

```text
LIB = $(FOAM_USER_LIBBIN)/libAcoustics_fix
```

编译通过，产物为 `libAcoustics_fix.so`；提交前已把 `Make/files` 改回 `libAcoustics`。2026-11-16 23:54 已用 `makeLibrary.sh` 正式生成并安装 `libAcoustics.so`，第 9 节的 `_m1` 运行加载的就是它（`/proc/<pid>/maps` 确认）。

另用 `Tutorials/vortexShed` 的 `cylinder` patch 做了 2 步单进程冒烟测试（`libs ("libAcoustics_fix.so")`）：FWH 对象正常加载、采样并输出 `OAP`，无崩溃。该测试只验证 `sampledPatch` 分支的运行路径；圆柱是凸体，新旧法向本来就一致，不能用来验证 `laptop_wall` 的符号。`laptop_wall` 的符号由 7.2 的几何检查和 9.2 的运行数据说明。

### 7.2 几何检查

检查对象：`constant/polyMesh` 的 `boundary`、`points`、`faces`。对每个 patch：

- `Cf`：面顶点平均；
- `Sf`：按面顶点顺序的 Newell 面积矢量；
- `ΣSf`、`Σn_heur dS`、`flip+` 比例。

关键结果：

```text
Σ Sf (wall)           = 0                 // 闭合
Σ (-Sf) dS (wall)     = 0                 // 正确法向
Σ n_heur dS (wall)    = 0.0224 m²         // 当前启发式
flip+ (wall)          = 85.5%             // 未翻转，仍指向固体
air_to_Cover ΣSf_y    = +0.01759 m²
air_to_Cover n_heur_y = +0.01759 m²       // 应翻成 -0.01759
impeller flip+        = 0.17%
impeller Σ n_heur dS  ≈ 1.5e-6 m²
```

### 7.3 运行对比

从 `log.pimpleFoam` 解析每个 `Starting acoustics probe` 后的 `OAP` 行。三个对象 × 三个源面，每个对象每个时间步 3 行 `OAP`，顺序是 `impeller1`、`impeller2`、`laptop_wall`。

`openfoam_fwh_m4_all`（旧库）在 0.014–0.0164 s：

| 量 | wall | impeller1 | impeller2 |
|---|---:|---:|---:|
| OAP RMS / Pa | 0.197 | 0.022 | 0.019 |
| 5–20 kHz RMS / Pa | 0.193 | 0.010 | 0.011 |

`openfoam_fwh_m4`（叶轮单独）同窗口叶轮之和 0.0595 Pa；all-wall 叶轮之和 0.0590 Pa，均值都是 0.0442。总 `p'` 0.194 vs 0.0595，约 +10.3 dB。

修复后的实测见第 9 节。先给结论：公共窗口 0.03–0.0529 s 下，wall 20–200 Hz 从 0.0133 降到 0.0013 Pa（−20.2 dB），但 5–20 kHz 从 0.1440 到 0.1449 Pa（+0.05 dB）；总 OASPL 77.46→76.88 dB，L_A 73.62→74.00 dBA。wall 仍约占总波动能量 97.5%，总级仍比叶轮单独高约 19 dB。第 9 节给出逐面 OAP、时域漂移、相关系数和能量预算。

### 7.4 复现步骤

1. 停掉加载旧库的运行，`wmake` 生成新的 `libAcoustics.so`（已完成）。
2. 从 0 或保存的时间重跑 `pimpleFoam -parallel`，保持 `system/fwhControl` 不变。本次已从 0 重跑为 `openfoam_fwh_m4_all_m1`（48 rank）。
3. 用 `parse OAP` 脚本比较 wall/impeller 的 OAP；先看 `FwhImpellers`（无延迟），再看 `FixedDelay`。本次结果见 §9。
4. 如果 wall 仍大（本次已确认，5–20 kHz 几乎不变）：把 `laptop_wall` 拆成 `cover`、`case`、`fins` 等独立 surface，定位是哪一块；同时检查 cover 的面尺度和 max Courant，并按 §9.8 做远场 observer 与 dt/CFL 复算。

---

## 8. 阶段性结论

1. **性能问题**的根因是 `tdPrimitive::dot` 的平方分配；当前分支已用一次分配、单次采样、观测时间网格解决，声学开销降到流动以下，内存从按面历史降到每麦克风一条信号。
2. **`laptop_wall` 的质心启发式确实错了**：7 个 wall patch 合计是闭合面，但启发式只翻了 14.5% 的面，`Σ n dS = 0.0224 m²`，cover 的净面积矢量没有被翻。修复为 `sampledPatch` 直接用 `-Sf/|Sf|` 后，几何上 `Σ n dS = 0`。
3. **2026-11-17 实测（公共窗口 0.03–0.0529 s）：法向修复只解决了一部分问题**：
   - wall 均值 `−0.1915 → −0.0765 Pa`（−60%）；20–200 Hz `0.0133 → 0.0013 Pa`（−20.2 dB），200 Hz–1 kHz −12.8 dB；
   - 5–20 kHz `0.1440 → 0.1449 Pa`（**+0.05 dB**）；20–50 kHz `0.1130 → 0.1095 Pa`（−0.27 dB）；
   - 总 OASPL `77.46 → 76.88 dB`（−0.58），`L_A` `73.62 → 74.00 dBA`（+0.38）；
   - wall AC RMS `0.1868 → 0.1835 Pa`，仍占总方差 **97.5%**，比叶轮两面之和高 **16 dB**；
   - 旧/新总声压相关系数 **−0.58**（wall −0.65），说明壁面项主要是反号，不是消失。
4. **机理**：低频空间相干，`Σ n dS` 是否为零决定相消/相加，所以修复有效；高频空间不相干，翻转法向只改符号图案、不改方差，所以 SPL 不变。5–20 kHz 的 wall 项是壁面压力载荷本身（cover 网格/CFL、近场、表面集、未解析高频）。
5. **结论**：法向 bug 已修复（几何闭合性 + 低频/直流 + 叶轮不变性）；但“wall 高频贡献过大、总声压高约 19 dB”的问题未解决。验收标准见 §9.8。
6. **仍待做**：拆分 wall、远场 observer、dt/CFL、按面去均值、`tauMin` 按面、与 scFLOW 对齐；旧 `_all` 的 wall 绝对值不能作为最终结论，叶轮单独稳态 AC 约 `0.04 Pa` 仍是可信基线（早期 OAP `0.0595 Pa` 含均值，口径不同）。

---

## 9. 实测复核与信息融合（2026-11-17）

> 本节把 §5 的几何/源码分析、§7.3 的早期 OAP 快照，与 2026-11-17 新库 `_m1` 的逐面 OAP、SPL、1/3 倍频程、A 计权、20–50 kHz、时域漂移和相干性结果合并。除特别注明外，所有新旧对比都用 **0.03–0.0529 s** 的公共稳态窗口，避免启动瞬态、不同结束时间和不同 `responseDelay` 时基造成的口径差。

### 9.1 对照实验设计与有效性

| 项目 | 旧库 `_all` | 新库 `_all_m1` | 叶轮单独基线 |
|---|---|---|---|
| 算例 | `openfoam_fwh_m4_all` | `openfoam_fwh_m4_all_m1` | `openfoam_fwh_m4` |
| 法向 | 质心启发式（`Σ n dS = 0.0224 m²`） | `sampledPatch` 用 `-Sf`（`Σ n dS = 0`） | 同旧库，但无 `laptop_wall` 源面 |
| 库 | 旧 `libAcoustics.so` | 2026-11-16 23:54 构建的 `libAcoustics.so` | 旧库 |
| 数据终点 | 0.05291 s（已停止） | ≥0.06247 s（仍在运行） | 0.10000 s |
| 声源面 | 2 叶轮 + `laptop_wall`（7 patch） | 同左 | 2 叶轮 |
| 对象 | `FwhImpellers`、`FixedDelay`、`FixedDelay2` | 同左 | 同左 |

**对照有效性检查：**

1. **新库确实生效**：`_m1` 进程的 `/proc/<pid>/maps` 指向 2026-11-16 23:54 的 `libAcoustics.so`；该库由 §5.5 的 `updateNormals()` 代码编译而来。
2. **流动与时间基一致**：同一窗口内两个叶轮面的 OAP 新旧逐位相同（`FwhImpellers`：impeller1 RMS 0.0331 Pa、均值 0.0249 Pa；impeller2 RMS 0.0320 Pa、均值 0.0256 Pa；`FixedDelay`/`FixedDelay2` 同样一致到 1e-4 Pa）。因此所有差异都可归因于 `laptop_wall`。
3. **窗口公共且稳态**：0–0.01 s 有启动瞬态（峰值可达 57.9 Pa），0.01–0.03 s 仍在建立；0.03 s 后 wall 均值和叶轮 OAP 都进入稳定段。旧数据只到 0.0529 s，所以公共窗口取 0.03–0.0529 s（2291 点，`dt = 1e-5 s`，`df ≈ 43.65 Hz`）。
4. **基线只用于量级**：`openfoam_fwh_m4` 是叶轮单独算例，网格/流场与 `_all` 不完全相同，不能做逐点相减；但它给出了“没有 wall 时总级应在什么量级”的独立参照。

**本文的量的定义**（避免第 9.2 节出现“RMS”口径混淆）：

- **时域 AC RMS**：`sqrt(mean((p−mean(p))²))`，含 0–50 kHz 全部频率；
- **PSD 带内 RMS**：`sqrt(∫_band PSD df)`，单边 Hann 窗；
- **窄带 SPL**：单根谱线幅值 `A/√2` 对 `p_ref`；
- **1/3 倍频程 / OASPL / L_A**：由 PSD 带内积分，A 计权按 IEC 61672-1、1 kHz 归一化；
- **OAP**：`log.pimpleFoam` 中每个源面单独输出的观测点声压贡献，不是三个面的总 `p'`；
- 参考声压 `p_ref = 20 µPa`。

### 9.2 预期签名与实测结果总表

把 §5 的几何结论、§5.7 的预期和本次实测放在同一张表里，可以直接看出“哪一部分被修好了、哪一部分没有”：

| 检查项 | §5 几何/源码预期 | 旧库实测 | 新库实测 | 判定 |
|---|---|---:|---:|---|
| wall 法向闭合性 `Σ n dS` | 0.0224 → 0 m² | 0.0224 m² | **0** | ✅ 已修 |
| wall OAP 均值 | 稳态/均匀载荷应相消 | −0.1915 Pa | **−0.0765 Pa**（−60%） | ⚠️ 部分 |
| wall 20–200 Hz RMS | 低频相干分量应大幅下降 | 0.0133 Pa | **0.0013 Pa（−20.2 dB）** | ✅ 已修 |
| wall 200 Hz–1 kHz RMS | 同上 | 0.0061 Pa | **0.0014 Pa（−12.8 dB）** | ✅ 已修 |
| wall 1–5 kHz RMS | 应小幅下降 | 0.0062 Pa | 0.0050 Pa（−1.9 dB） | ◐ 有限 |
| wall 5–20 kHz RMS | 若为法向问题则应下降 | 0.1440 Pa | **0.1449 Pa（+0.05 dB）** | ❌ 未变 |
| wall 20–50 kHz RMS | 同上 | 0.1130 Pa | 0.1095 Pa（−0.27 dB） | ❌ 未变 |
| 叶轮 OAP | 修复不应改变 | 0.0331 / 0.0320 Pa | **0.0331 / 0.0320 Pa** | ✅ 对照通过 |
| 总 `p'` 均值漂移 | 旧漂移应消失 | −0.10 → −0.18 Pa | **稳定在 −0.026 Pa** | ✅ 已修 |
| 总时域 AC RMS | 预期接近叶轮单独 ~0.04 Pa | 0.1916 Pa | **0.1863 Pa（−0.24 dB）** | ❌ 未达 |
| 总 OASPL 20–20 kHz | 预期接近 57.7 dB | 77.46 dB | **76.88 dB（−0.58 dB）** | ❌ 未达 |
| 总 5–20 kHz | 预期显著下降 | 77.40 dB | **76.87 dB（−0.53 dB）** | ❌ 未变 |
| 总 L_A 20–20 kHz | 预期下降 | 73.62 dBA | **74.00 dBA（+0.38 dB）** | ❌ 略升 |

这张表是全文的核心：**法向修复在低频/直流上完全符合几何预期，在高频上几乎无效**。下面给出每一行的原始数据和解释。

### 9.3 逐面 OAP：wall 的均值、波动与频带分解

#### 9.3.1 `FwhImpellers` 的 wall 频带分解

对 wall OAP 时程做与总声压相同的 Hann/PSD 处理（0.03–0.0529 s）：

| 量 | 旧库 `_all` | 新库 `_m1` | 变化 |
|---|---:|---:|---:|
| 均值 / Pa | −0.1915 | **−0.0765** | 直流降 60% |
| 时域 AC RMS / Pa | 0.1868 | **0.1835** | **−0.15 dB** |
| 0–20 Hz RMS / Pa | 0.0033 | 0.0000 | 漂移消失 |
| 20–200 Hz RMS / Pa | 0.0133 | **0.0013** | **−20.2 dB** |
| 200 Hz–1 kHz RMS / Pa | 0.0061 | **0.0014** | **−12.8 dB** |
| 1–5 kHz RMS / Pa | 0.0062 | 0.0050 | −1.9 dB |
| 5–20 kHz RMS / Pa | 0.1440 | **0.1449** | **+0.05 dB** |
| 20–50 kHz RMS / Pa | 0.1130 | 0.1095 | −0.27 dB |
| 20–20 kHz RMS / Pa | 0.1449 | 0.1450 | 0.00 dB |
| 20–50 kHz 全带 RMS / Pa | 0.1837 | 0.1818 | −0.09 dB |

> 注意：wall 的能量并不只在 5–20 kHz。20–50 kHz 的 RMS 也有 0.11 Pa 量级；也就是说，`dt = 1e-5 s`（`fs = 100 kHz`）下 20 kHz 以上的“不可听”高频占了 wall 波动的很大一部分。第 9.5 节的总级会看到这一点。

#### 9.3.2 三个对象的 wall 均值/波动

| 对象 | wall 均值 / Pa（旧→新） | wall RMS / Pa（旧→新） | wall **AC** RMS / Pa（旧→新） | AC 变化 |
|---|---:|---:|---:|---:|
| `FwhImpellers` | −0.1915 → −0.0765 | 0.2675 → 0.1989 | **0.1868 → 0.1835** | −0.15 dB |
| `FwhImpellersFixedDelay` | −0.1411 → −0.0747 | 0.2360 → 0.1920 | **0.1892 → 0.1768** | −0.59 dB |
| `FwhImpellersFixedDelay2` | −0.1872 → −0.0761 | 0.2606 → 0.1898 | **0.1813 → 0.1739** | −0.36 dB |

三个对象的规律一致：**均值大幅下降，AC 波动几乎不变**。RMS 的下降几乎全部来自均值（RMS² = mean² + AC²），不是来自脉动幅值。

#### 9.3.3 叶轮面的不变性

`FwhImpellers` 的逐面 OAP（Pa）：

| 面 | 旧：均值 / RMS | 新：均值 / RMS | 5–20 kHz RMS（旧=新） | 20–50 kHz RMS（旧=新） |
|---|---:|---:|---:|---:|
| impeller1 | 0.0249 / 0.0331 | 0.0249 / 0.0331 | 0.0075 | 0.0216 |
| impeller2 | 0.0256 / 0.0320 | 0.0256 / 0.0320 | 0.0081 | 0.0189 |
| 两面之和（方均根） | — | — | 0.0110 | 0.0287 |

`FixedDelay` 与 `FixedDelay2` 的叶轮面同样逐位一致。这是本次对比最重要的控制变量：**法向修复只动了 wall，没有动叶轮，也没有改流动**。

#### 9.3.4 能量预算

新库 `FwhImpellers`、0.03–0.0529 s：

```text
wall AC RMS                 = 0.1835 Pa
impeller1 AC RMS           = 0.0218 Pa
impeller2 AC RMS           = 0.0193 Pa
impeller 两面方均根        = 0.0291 Pa
总 AC RMS（实测）          = 0.1863 Pa
wall 占总方差比例          = 0.1835² / (0.1835² + 0.0291²) ≈ 97.5%
wall / impeller 幅值比     = 20 lg(0.1835 / 0.0291) ≈ +16.0 dB
wall 5–20k / impeller 5–20k = 20 lg(0.1449 / 0.0110) ≈ +22.4 dB
```

也就是说，**总声压的 97.5% 方差来自 wall**；把 wall 完全消掉，总 AC RMS 应落到 ~0.03 Pa（约 64 dB）量级，而不是现在的 0.186 Pa。这是判断“问题是否解决”的最直接能量指标。

### 9.4 时域漂移、相关性与“反号而非消失”

#### 9.4.1 总 `p'` 的分段均值

每 5 ms 一段的均值（Pa），`FwhImpellers`：

| 区间 / s | 旧库 `_all` | 新库 `_m1` | 叶轮单独 |
|---|---:|---:|---:|
| 0.030–0.035 | −0.097 | −0.024 | +0.051 |
| 0.035–0.040 | −0.132 | −0.027 | +0.052 |
| 0.040–0.045 | −0.146 | −0.026 | +0.049 |
| 0.045–0.050 | −0.176 | −0.027 | +0.049 |
| 0.050–0.0529 | −0.164 | −0.027 | +0.051 |

旧库的均值在 23 ms 内漂了约 −0.08 Pa，这是一个低频斜坡；它的能量落在 FFT 的第一根谱线（43.65 Hz）附近，表现为 40–130 Hz 的“虚假低频”。新库的均值稳定在 −0.026 Pa（残差是壁面非均匀稳态载荷，见 9.7 的“去均值”建议）。

#### 9.4.2 相关系数

| 比较 | `FwhImpellers` | `FixedDelay` | `FixedDelay2` |
|---|---:|---:|---:|
| 总 `p'`：旧 vs 新 | **−0.584** | −0.589 | −0.568 |
| wall OAP：旧 vs 新 | **−0.649** | −0.615 | −0.602 |
| wall vs 叶轮（新库） | −0.041 | −0.079 | −0.077 |
| wall vs 总 `p'`（新库） | 0.976 | 0.987 | 0.986 |

三个结论：

1. **旧/新负相关**：说明法向修复把 wall 信号中相当大的一部分**反了号**，而不是把它消掉；`−0.65` 而不是 `−1`，是因为旧法向只错了 85.5% 的面（cover 等），仍有 14.5% 原本就是对的。
2. **wall 与叶轮近似不相关**：wall 不是叶轮力的物理反作用，而是一个独立的壁面压力载荷信号。早期窗口的 −0.007 在稳态窗口仍然是 −0.04 量级。
3. **wall 与总 `p'` 相关 0.98**：总声压基本就是 wall 信号，再次说明“总级没降”是因为 wall 的波动没降。

#### 9.4.3 方差守恒的直观解释

如果 wall 的脉动在空间上完全不相干，那么把 85.5% 的面反号只会改变各面贡献的**符号图案**，不会改变总方差：

```text
E[ |Σ_i p_i n_i dS_i|² ] ≈ Σ_i E[p_i²] dS_i²     （交叉项因不相干而平均掉）
```

方差只依赖 `p_i²` 和面积，不依赖 `n_i` 的正负。所以高频 SPL 对法向符号不敏感——这正是 9.3.1 中 5–20 kHz 只变 +0.05 dB 的原因。相反，低频压力在壁面上空间相干，交叉项不可忽略，`Σ n dS` 是否为零决定了它们相消还是相加，所以法向修复对低频有效。**同一套法向修复在低频和高频表现出完全不同的效果，不是修复不稳定，而是两个频段的物理相干性不同。**

### 9.5 总级、A 计权与全频带

#### 9.5.1 三个对象的总级与四段频带

`FwhImpellers`：

| 指标 | 旧库 | 新库 | 叶轮单独 | Δ(新−旧) |
|---|---:|---:|---:|---:|
| OASPL 20 Hz–20 kHz / dB | 77.46 | 76.88 | 57.73 | **−0.58** |
| L_A 20 Hz–20 kHz / dBA | 73.62 | 74.00 | 56.83 | **+0.38** |
| 时域 AC RMS / Pa | 0.1916 | 0.1863 | 0.0401 | −0.24 dB |
| 20–100 Hz / dB | 56.71 | 28.82 | 36.18 | **−27.89** |
| 100 Hz–1 kHz / dB | 52.45 | 34.68 | 36.85 | **−17.78** |
| 1–5 kHz / dB | 51.87 | 47.93 | 44.31 | −3.94 |
| 5–20 kHz / dB | 77.40 | 76.87 | 57.46 | **−0.53** |

`FwhImpellersFixedDelay`：

| 指标 | 旧库 | 新库 | 叶轮单独 | Δ |
|---|---:|---:|---:|---:|
| OASPL / dB | 77.92 | 77.22 | 57.98 | −0.70 |
| L_A / dBA | 74.08 | 74.30 | 56.93 | +0.22 |
| 时域 AC RMS / Pa | 0.1921 | 0.1768 | 0.0415 | −0.72 dB |
| 20–100 Hz / dB | 58.80 | 33.43 | 41.69 | −25.37 |
| 100 Hz–1 kHz / dB | 52.70 | 34.97 | 38.34 | −17.72 |
| 1–5 kHz / dB | 50.80 | 47.27 | 41.47 | −3.53 |
| 5–20 kHz / dB | 77.85 | 77.22 | 57.73 | −0.63 |

`FwhImpellersFixedDelay2`：

| 指标 | 旧库 | 新库 | 叶轮单独 | Δ |
|---|---:|---:|---:|---:|
| OASPL / dB | 77.55 | 76.92 | 57.71 | −0.63 |
| L_A / dBA | 73.68 | 74.01 | 56.78 | +0.33 |
| 时域 AC RMS / Pa | 0.1850 | 0.1741 | 0.0418 | −0.53 dB |
| 20–100 Hz / dB | 57.00 | 27.81 | 37.21 | −29.18 |
| 100 Hz–1 kHz / dB | 51.87 | 34.49 | 36.92 | −17.38 |
| 1–5 kHz / dB | 51.44 | 47.66 | 43.99 | −3.78 |
| 5–20 kHz / dB | 77.49 | 76.92 | 57.44 | −0.58 |

三个对象完全同构：**低频 −18…−29 dB，高频 −0.5…−0.6 dB，总级 −0.6…−0.7 dB**。`FixedDelay` 的绝对值和 `FwhImpellers` 略有差别，是因为 `tauMin`/延迟改变了观测时间基（§5.7），但“低频降、高频不降”的结论不受影响。

#### 9.5.2 到 Nyquist 的全频带（`FwhImpellers`）

| 频带 | 旧 OASPL | 新 OASPL | 叶轮单独 | 旧 L_A | 新 L_A | 叶轮单独 L_A |
|---|---:|---:|---:|---:|---:|---:|
| 20–20 kHz | 77.46 | 76.88 | 57.73 | 73.62 | **74.00** | 56.83 |
| 20–50 kHz | 79.48 | 79.30 | 65.93 | 73.83 | **74.15** | 57.19 |
| 仅 20–50 kHz | 75.19 | 75.60 | 65.22 | 60.66 | 59.42 | 46.17 |

- 未计权 OASPL 算到 50 kHz 会再高约 2 dB；20–50 kHz 单独也有 75 dB 量级，叶轮单独的 20–50 kHz 也有 65.2 dB。这部分很可能是**未解析的时间/网格高频**，不能当作可听声。
- A 计权在 20 kHz 以上衰减很快，所以 `L_A` 对 20–50 kHz 不敏感（20–20k 与 20–50k 只差约 0.2 dB）；A 计权对比的结论是稳的。
- 新库 `L_A` 反而略高（+0.38 dBA），原因见 9.5.4：高频能量在 5–10 kHz 增加、在 16–20 kHz 减少。

#### 9.5.3 1/3 倍频程关键点（未计权，`FwhImpellers`）

| fc / Hz | 旧库 / dB | 新库 / dB | 叶轮单独 / dB |
|---:|---:|---:|---:|
| 40 | 56.64 | **26.85** | 35.29 |
| 80 | 38.69 | **24.43** | 28.84 |
| 125 | 46.98 | **22.54** | 27.08 |
| 200 | 32.93 | **14.18** | 25.47 |
| 400 | 43.82 | **14.92** | 28.17 |
| 800 | 44.55 | **30.12** | 31.68 |
| 1000 | 45.49 | **28.78** | 34.37 |
| 2000 | 46.73 | 43.31 | 43.19 |
| 5000 | 46.61 | **49.94** | 30.63 |
| 8000 | 71.15 | **72.82** | 57.01 |
| 12500 | 71.32 | **69.45** | 41.98 |
| 20000 | 70.08 | **68.24** | 50.32 |

- 40–1000 Hz：新库比旧库低 14–32 dB，部分带甚至低于叶轮单独基线（说明 wall 与叶轮在低频发生相消，或基线算例的低频本身不同；见 9.1 的基线口径说明）。
- 2 kHz 以上：新旧几乎重合；5–10 kHz 新库反而高 1–7 dB，12.5–20 kHz 低 1–2 dB。这是 `L_A` 略升的直接原因。

#### 9.5.4 A 计权 1/3 倍频程（dBA，`FwhImpellers`）

| fc / Hz | 旧库 | 新库 | 叶轮单独 |
|---:|---:|---:|---:|
| 200 | 22.1 | **3.3** | 14.6 |
| 500 | 41.4 | **25.7** | 21.7 |
| 1000 | 45.5 | **28.8** | 34.4 |
| 2000 | 47.9 | 44.5 | 44.4 |
| 4000 | 42.6 | 40.1 | 22.2 |
| 5000 | 47.2 | **50.5** | 31.2 |
| 8000 | 70.0 | **71.7** | 55.9 |
| 10000 | 56.9 | **59.5** | 37.6 |
| 16000 | 67.1 | **65.2** | 36.0 |
| 20000 | 60.7 | **58.9** | 41.0 |

`L_A` 是“能量加权 + A 计权”的结果：5–10 kHz 的上升（+1.7…+3.3 dBA）超过了 16–20 kHz 的下降（−1.8…−1.9 dBA），所以总 `L_A` 从 73.62 升到 74.00 dBA。这不是“高频变差”，而是**频谱重心向 5–10 kHz 移动**；未计权总能量仍然略降（−0.58 dB）。

#### 9.5.5 窄带第一根谱线与低频

旧库窄带谱在 43.65 Hz（`df` 的第一根非零谱线）为 **58.4 dB**，新库 **28.6 dB**，叶轮单独 37.1 dB；130.9 Hz 为 50.3 / 14.4 / 26.9 dB。43.65 Hz 正是 22.9 ms 窗口的频率分辨率，旧库的慢漂移在这里泄漏成“低频音”；新库均值稳定后，这根谱线随之消失。这个细节与 9.4.1 的分段均值表互相印证。

### 9.6 为什么低频有效、高频无效：机理汇总

1. **低频：空间相干 → `Σ n dS` 决定相消。** 闭合壁面上的均匀/低频压力近似同相，积分 `∫ p n dS ≈ p Σ n dS`。旧法向 `Σ n dS = 0.0224 m²`，把本应相消的稳态载荷变成一个净源；新法向 `Σ n dS = 0`，均匀分量严格相消，慢漂移和 20–200 Hz 虚假声随之消失（−20.2 dB）。
2. **高频：空间不相干 → 方差与符号无关。** 5–20 kHz 的壁面压力相关长度远小于 patch 尺度，各面贡献的交叉项平均为零，`E|Σ p_i n_i dS_i|² ≈ Σ E[p_i²] dS_i²`。把 85.5% 的面反号只改变符号图案，不改变方差，所以 SPL 只变 +0.05 dB。
3. **20–50 kHz 是另一块大头。** wall 在 20–50 kHz 的 RMS 有 0.11 Pa（约 75 dB），与 5–20 kHz 的 0.145 Pa 同量级；这部分很可能是 `dt = 1e-5 s`、max Courant ~4.5–11 和 cover 粗网格下的未解析/数值高频。法向修复对它的预期本来就是“无效”。
4. **近场项可能放大 wall。** 麦克风在 `(0.0062, 0.1, 0.2)`，位于空气网格包围盒内、离壁面较近；Farassat 1A 含 `1/r²` 近场项，wall 的高频不一定全是传播声。需要用远场 observer 验证 `1/r` 衰减。
5. **`tauMin` 只影响延迟对象。** `FwhImpellers`（`fixedResponseDelay false`）没有延迟，仍然出现同样的高频；所以高频残留不是 `tauMin` 全局耦合造成的。`tauMin` 只解释 `FixedDelay` 与 `FwhImpellers` 的绝对差异。

> 一句话：**法向修复解决的是“闭合面稳态载荷不闭合”这个数学错误；5–20 kHz 的 wall 项是壁面压力载荷本身的物理/数值内容，不在这个修复的作用域内。**

### 9.7 与 scFLOW 差异的再评估（融合 §5.6）

按“现有证据强度”排序，而不是按猜测排序：

| 假设 | 现有证据 | 判定 | 下一步 |
|---|---|---|---|
| **表面集不同**：scFLOW 可能不含 cover/内部壁面，或用封闭可渗透面 | cover 占 wall 面积 73%，新库 5–20 kHz 几乎不变；wall 能量集中在 cover 量级 | **最强** | 拆分 wall，逐 patch 输出 OAP；对齐 scFLOW 表面集 |
| **cover 网格/CFL**：cover 平均面尺度 ~1.6 mm，case ~0.27 mm，叶轮 ~0.17 mm；max Courant ~4.5–11 | 20–50 kHz 有 0.11 Pa；高频对法向不敏感，符合未解析高频特征 | **强** | `deltaT ≈ 2e-6`（maxCo≈1）或加密 cover，短段复算 |
| **近场 `1/r²`**：mic 距壁面近，wall 高频可能不是传播声 | wall 5–20k 0.145 Pa 远大于叶轮 0.011 Pa；无法从单点判断 | **中** | 加 0.5/1/2 m 远场 observer，检查是否按 `1/r` 衰减 |
| **固体壁面 vs 可渗透面**：自由场 1/r 积分不含遮挡/反射，内部壁面会被高估 | `laptop_wall` 含 CPU/Cu block 等内部面；scFLOW 口径未知 | **中** | 与 scFLOW 对齐表面集后再比绝对增量 |
| **法向符号**：旧法向 `Σ n dS ≠ 0` | 低频 −20 dB、均值 −60%，几何闭合性已验证；高频不变 | **低频已证实；高频已排除** | 无需再改法向 |
| **`tauMin` 全局耦合** | `FwhImpellers` 无延迟仍有高频；仅 `FixedDelay` 绝对值不同 | **高频已排除；时基问题仍在** | 按面/按 patch 取 `tauMin` |

### 9.8 验收标准与下一步（按优先级）

| 优先级 | 动作 | 预期/判据 | 验收标准 |
|---|---|---|---|
| P0 | 把 `laptop_wall` 拆成 `Cover`、`case1/2`、`fins`、`CPU/Cu_block` 独立 surface | 找出 5–20 kHz 的主要贡献块 | 单块贡献 >80% 即可锁定 |
| P0 | 加 0.5 / 1 / 2 m 远场 observer | 传播声应按 `1/r` 衰减；近场衰减更快 | 若 1 m 处 wall 高频降 >6 dB，说明当前以近场为主 |
| P1 | `deltaT ≈ 2e-6`（或 `adjustTimeStep` + `maxCo 0.6`）短段复算 | 若 5–20 kHz 降 >3 dB，说明是数值高频 | 与基准段比较同带宽 RMS |
| P1 | 壁面压力按面减时均 / 直接采 `p'` | 消除非均匀稳态载荷的直流 | wall 均值 <0.01 Pa；20–200 Hz <0.001 Pa |
| P2 | `tauMin` 按面/按 patch | `FixedDelay` 的叶轮 OAP 应与 `FwhImpellers` 一致 | 叶轮 OAP 差 <5% |
| P2 | 与 scFLOW 对齐表面集、observer 距离、网格 | 口径一致后再比绝对增量 | 同一表面集、同一 observer、同量级网格 |

**“问题解决”的量化标准（建议）：**

- wall 5–20 kHz RMS ≤ 0.02 Pa（当前 0.145 Pa，需降约 17 dB）；
- wall AC RMS ≤ 0.05 Pa（当前 0.184 Pa）；
- 总 OASPL 20–20 kHz 落在叶轮单独基线 +3 dB 以内，即约 **58–61 dB**（当前 76.9 dB）；
- `L_A` ≤ 60 dBA（当前 74.0 dBA）；
- wall 均值 ≤ 0.01 Pa（当前 −0.0765 Pa）。

在这些标准达到之前，只能说“法向 bug 已修复”，不能说“wall 声压异常已解决”。

### 9.9 图、数据与复现

**本次新增（2026-11-17，三对象、时域+1/3 倍频程+窄带）：**

- [诊断图：wall OAP 时程 + 频带柱状图](/home/ubuntu/shared/spl_compare/m1_vs_all_diagnosis.png)
- [FwhImpellers 三面板图](/home/ubuntu/shared/spl_compare/m1_vs_all_FwhImpellers.png)
- [FwhImpellersFixedDelay 三面板图](/home/ubuntu/shared/spl_compare/m1_vs_all_FwhImpellersFixedDelay.png)
- [FwhImpellersFixedDelay2 三面板图](/home/ubuntu/shared/spl_compare/m1_vs_all_FwhImpellersFixedDelay2.png)
- [完整报告](/home/ubuntu/shared/spl_compare/m1_vs_all_report.md)
- 数值：`m1_vs_all_<对象>_1_3oct.csv`、`m1_vs_all_<对象>_narrowband.csv`
- 脚本：[m1_vs_all_analysis.py](/home/ubuntu/shared/spl_compare/m1_vs_all_analysis.py)、[m1_vs_all_diagnosis.py](/home/ubuntu/shared/spl_compare/m1_vs_all_diagnosis.py)

**上一轮补充（A 计权、20–50 kHz）：**

- [A 计权对比图（FwhImpellers）](/home/ubuntu/shared/spl_compare/spl_compare_FwhImpellers_A.png)
- [A 计权对比图（FwhImpellersFixedDelay）](/home/ubuntu/shared/spl_compare/spl_compare_FwhImpellersFixedDelay_A.png)
- [A 计权与全频带汇总](/home/ubuntu/shared/spl_compare/spl_compare_summary.md)
- [未计权对比图（FwhImpellers）](/home/ubuntu/shared/spl_compare/spl_compare_FwhImpellers.png)
- [上一轮绘图脚本](/home/ubuntu/shared/spl_compare/make_spl_compare.py)

**复现命令：**

```bash
python3 /home/ubuntu/shared/spl_compare/m1_vs_all_analysis.py
python3 /home/ubuntu/shared/spl_compare/m1_vs_all_diagnosis.py
```

脚本只依赖 Python 标准库 + PIL，不需要 numpy；使用精确 DFT（Bluestein），因此 `df` 与记录长度一致（43.65 Hz），不是补零后的近似值。

> 新库 `_m1` 仍在运行。等它跑到更晚的时间后，重新运行上述脚本即可刷新到更长的窗口；结论所依赖的 0.03–0.0529 s 公共窗口不受影响。若要把窗口延长到 0.06 s，需要同时确认旧库数据已无法延长，否则只能用新库自己的时间演化做趋势检查，不能做新旧同窗对比。

### 9.10 数据量与频率分辨率可用性

这一节回答“现有数据够不够做 20 Hz–20 kHz / 5–20 kHz 的 SPL”，只讨论记录长度和频率分辨率，不改变 §9.5–9.7 的物理/数值结论。

#### 9.10.1 当前记录

| 项目 | 值 |
|---|---|
| 新库 `_m1` 全记录 | `t = 1e-5 … ≥0.06247 s`，约 6250 点 |
| 新旧公共窗口 | `0.03–0.0529 s`，2291 点 |
| 采样 | `fs = 100 kHz`，Nyquist **50 kHz** |
| 频率分辨率 | 全记录 `df ≈ 16 Hz`；公共窗口 `df ≈ 43.65 Hz` |
| 20 kHz 采样点数 | 5 点/周期；SPL 够用，波形峰值不一定够 |
| 20 Hz 周期 | 0.05 s；全记录约 **1.25 个周期**，公共窗口约 **0.46 个周期** |

#### 9.10.2 分目标判定

| 分析目标 | 当前数据 | 判定 |
|---|---|---|
| **20–20 kHz 总 OASPL / L_A** | 5–20 kHz 主导，公共窗口 bin 数足够 | **够用**（低频带缺失，但对总级影响小） |
| **5–20 kHz 1/3 倍频程** | 每带 26–106 个 bin（公共）/72–289 个（全记录） | **够用** |
| **5–20 kHz 窄带/音调** | `df ≈ 43.65 Hz`（公共）/16 Hz（全记录） | **仅能分开 >44 Hz / >16 Hz 的峰**；高分辨率音调不够 |
| **≥200–315 Hz 1/3 倍频程** | 公共窗 1–2 bin，全记录 3–5 bin | **边际/勉强够**；公共窗误差约 1–2 dB |
| **20–100 Hz 1/3 倍频程** | 公共窗 <1 bin，全记录 0.3–1.4 bin | **不够** |
| **20 Hz 窄带 SPL** | 全记录 1.25 个周期，`df ≈ 16 Hz` | **不够**；一个 bin 不能代表 20 Hz |
| **20 kHz 上限** | `fs = 100 kHz`，Nyquist 50 kHz | **采样够**；物理精度仍受 CFL/网格限制 |

#### 9.10.3 5–20 kHz 的 bin 数与统计不确定度

1/3 倍频程带宽为 `fc × 0.231`；对宽带稳态信号，带级标准不确定度粗略为 `1σ ≈ 4.34/√(B·T)` dB：

| fc | 带宽 | 公共窗 bin 数 | 全记录 bin 数 | 公共窗 1σ | 全记录 1σ |
|---:|---:|---:|---:|---:|---:|
| 5 kHz | 1.16 kHz | ~26 | ~72 | ~0.84 dB | ~0.51 dB |
| 8 kHz | 1.85 kHz | ~42 | ~115 | ~0.67 dB | ~0.40 dB |
| 10 kHz | 2.31 kHz | ~53 | ~144 | ~0.60 dB | ~0.36 dB |
| 16 kHz | 3.70 kHz | ~85 | ~230 | ~0.47 dB | ~0.29 dB |
| 20 kHz | 4.62 kHz | ~106 | ~289 | ~0.42 dB | ~0.26 dB |

- 5–20 kHz 的 1/3 倍频程在当前公共窗口已有 **26–106 个 bin**，全记录 **72–289 个 bin**；数据量不是 5–20 kHz 的限制。
- 实际观测到的旧/新 wall 5–20 kHz 差只有 **+0.05 dB**，`L_A` 差 +0.38 dB，都在上表 1σ 量级内；能稳妥下的结论是“**没有明显改善**”，不能把 +0.38 dB 当作确定的高频恶化。
- 旧库数据只到 0.0529 s，所以新旧对比只能用 0.0229 s 公共窗；新库自己的 5–20 kHz 谱可以用 0.0625 s 全记录，结论不会变。

#### 9.10.4 20–100 Hz 为什么不够

1/3 倍频程 20 Hz 的带宽约 **4.6 Hz**（17.8–22.4 Hz）。要每带有 3–5 个独立 bin：

```text
df ≤ 1–1.5 Hz  →  T ≥ 0.7–1 s
```

同时 20 Hz 周期 0.05 s，至少需要约 10 个周期（0.5 s）才比较稳。当前：

- 公共窗 `df ≈ 43.65 Hz`：20 Hz 带只有 **0.1 个 bin**，25/31.5/50/63 Hz 也基本为空；
- 全记录 `df ≈ 16 Hz`：20 Hz 带 **0.29 个 bin**，25/31.5/50/63 Hz 为 0.36/0.45/0.72/0.91 个 bin；
- 20 Hz 全记录只有 **1.25 个周期**，公共窗 **0.46 个周期**。

所以图里 20–63 Hz 曲线断开是记录长度限制，不是零声压；这些带不能作为定量结论。

- 100 Hz 带：带宽约 23 Hz，`T ≥ 0.2 s` 可得到约 4–5 个 bin；
- 200 Hz 带：`T ≥ 0.1 s` 左右；
- 20 Hz 带：`T ≥ 0.5 s`（最好 1 s）。

#### 9.10.5 建议

1. **5–20 kHz 的 1/3 倍频程/宽带 SPL**：当前数据够用；为了降低方差，新库单独分析可用 0.0625 s 全记录，新旧对比仍用 0.03–0.0529 s 公共窗。
2. **20–20 kHz 的 OASPL/L_A**：当前数据够用；低频带缺失对总级影响小，但应在图上标注 20–100 Hz 不可用。
3. **要完整 20 Hz–20 kHz 的 1/3 倍频程曲线**：20–100 Hz 需要把记录延长到 **0.5–1 s**；按当前约 13.7 s/步，从 0.0625 s 到 0.5 s 约 **7 天**，到 1 s 约 **15 天**。
4. **不要用零填充、Welch 平均或降采样“补”20 Hz**：它们不能增加物理记录长度；20 Hz 需要更长的物理时间。
5. **5–20 kHz 的窄带峰**：如果只关心宽带 SPL，当前 `df` 够；如果要分辨窄带音调，至少用 0.0625 s 全记录（`df ≈ 16 Hz`），并确认峰间距 >16 Hz。

> 总结：**5–20 kHz 的数据量够；20–20 kHz 总级够；20–100 Hz 的 1/3 倍频程/20 Hz 窄带不够。** 当前 5–20 kHz 的结论不是被数据量限制，而是壁面高频本身（cover 网格/CFL、近场、表面集）需要按 §9.8 继续排查。

---

## 10. 时间/空间格式与高频数值噪声（2026-11-18）

### 10.1 `_all_m3` 的复制与清理

从 `_all_m1` 复制基础算例（不复制历史）：

- 路径：`/home/ubuntu/shared/openfoam_fwh_m4_all_m3`
- 内容：`0/`、`constant/`、`system/`、`Allrun`、`Allclean`
- 已清除：`processor*`、时间目录、`acousticData/`、`postProcessing/`、`log.*`、`perf.data`、压缩包
- 大小：约 781 MB
- `_all_m1` 仍在运行；`_all_m3` 独立，不影响它
- `system/fvSchemes.A0`、`fvSolution.A0`、`controlDict.A0` 保存了修改前的 A0 字典；`fvSolution.A3`、`controlDict.A3` 保存了 A3（dt 2e-6、PIMPLE 2/3/1）字典，便于回退/A-B

`checkMesh`（完整日志 `/tmp/checkMesh_m3.log`）：

```text
Mesh non-orthogonality Max: 58.1288  average: 7.4321
Max skewness = 5.5799, 1042 highly skew faces detected
Failed 1 mesh checks
```

`checkMesh` 写入的 `constant/polyMesh/sets/` 已删除，保持算例干净。1042 个高偏斜面本身就可能产生局部高频压力噪声，单靠升阶不一定能压住。

### 10.2 当前 A0 格式

| 项 | A0 / `_all_m1` | 阶次/说明 |
|---|---|---|
| 时间 | `ddtSchemes default Euler` | **一阶** |
| U 对流 | `div(phi,U) Gauss upwind` | **一阶**，数值耗散大 |
| 粘性项 | `div((nuEff*dev2(T(grad(U))))) Gauss linear` | 二阶 |
| 压力通量 | `div(meshPhi,p) Gauss linear` | 二阶 |
| 梯度 | `gradSchemes default Gauss linear` | 二阶 |
| 拉普拉斯 | `Gauss linear limited 0.5` | 二阶 + 限幅；偏斜/非正交处降阶 |
| 面法向梯度 | `snGradSchemes limited 0.5` | 限幅；偏斜处降阶 |
| 插值 | `interpolationSchemes linear` | 二阶 |
| 湍流 | `simulationType laminar` | 无湍流模型 |
| 时间步 | `deltaT 1e-5`，`adjustTimeStep no` | `maxCo 0.6` 实际未生效 |
| 实际 CFL | 日志 max Courant **4.5–6.4** | 时间误差很大 |
| PIMPLE | `nOuter 1`、`nCorrectors 2`、`nNonOrth 0` | 压力-速度耦合偏松 |
| 压力容差 | `p 1e-6/rel 0.1`、`pFinal 1e-6/0.01`、`pcorr 1e-2` | 偏松 |

准确说法是：**时间 Euler 一阶、U 对流 upwind 一阶；laplacian/snGrad 是 limited 0.5 的限幅低阶；grad/interpolation 是 linear 二阶。** 当前 CFL 4.5–6.4 下，时间/AMI/压力耦合误差很可能比空间格式阶次更主导。

### 10.3 提高阶次能否抑制高频数值噪声？

**结论：能提高速度和压力脉动精度，但不能简单等同于“抑制高频噪声”；盲目升阶可能让高频分量更明显。**

1. **一阶 upwind/Euler 是耗散的**，会压制小尺度/高频脉动。
   升到二阶后数值耗散减小，**已解析的高频分量通常会增多**，而不是减少：
   - 如果高频是“数值耗散掩盖下的物理脉动”，升阶会还原它们；
   - 如果高频是“数值色散/偏斜面/AMI 误差”，升阶可能让它更明显，尤其纯 `linear` 会产生过冲。

2. **当前 CFL > 4**，时间推进本身不在精度区间。
   只把空间改成二阶而不减小 `deltaT`，时间误差仍是主导；二阶时间格式在 CFL>1 时也可能不稳定或产生振荡。

3. **高频 wall 项的来源**更可能是：
   - 移动网格/AMI 插值误差（AMI 权重 min 约 0.49）；
   - 1042 个高偏斜面、cover 粗网格（平均面尺度约 1.6 mm）；
   - `nNonOrthogonalCorrectors 0` + 偏松的压力容差；
   - `laminar` 模型下 5–20 kHz 的壁面压力本来就不是解析湍流，可能是未解析/数值高频。

4. **时间格式**：
   - `backward`（BDF2）：二阶，高频阻尼比 Crank–Nicolson 大，**更有利于压噪声**，但也会阻尼物理脉动；
   - `CrankNicolson 0.9`：二阶、阻尼小，**保真度高但可能保留/放大高频**。

5. **空间格式**：
   - `limitedLinearV 1` 或 `linearUpwind grad(U)` 是二阶且有界/较稳；
   - 纯 `Gauss linear` 对 U 容易产生色散振荡，不建议直接替换 upwind；
   - `laplacian/snGrad` 从 `limited 0.5` 改 `corrected` 能提高压力精度，但当前 max skewness 5.58，`corrected` 可能不稳定；应先加 `nNonOrthogonalCorrectors` 并修偏斜面。

> 升阶是“提精度”，不是“降噪”。降噪更依赖减小 dt/CFL、压力耦合、AMI/偏斜面和网格；升阶后高频反而可能更丰富。

### 10.4 A0–A5 测试矩阵

| 算例 | dt/CFL | 时间 | U 对流 | 压力修正 | 目的 |
|---|---|---|---|---|---|
| A0 | 1e-5 / maxCo 4.5–6.4 | Euler | upwind | 当前 | 基线 |
| A1 | 2e-6 / maxCo ≈1 | Euler | upwind | 当前 | 判断 CFL/时间主导 |
| A2 | 2e-6 | backward | limitedLinearV 1 | 当前 | 时间+空间升阶 |
| A3（备份） | 2e-6 | backward | limitedLinearV 1 | nOuter2/nCorr3/nNonOrth1 | 时间+空间+压力耦合；`*.A3` |
| **A3.1（当前）** | **5e-6** | **backward** | **limitedLinearV 1** | **nOuter1/nCorr2/nNonOrth1** | **降低单步成本，先跑通** |
| A4 | 2e-6 | backward | limitedLinearV 1 | corrected + nNonOrth2 | 压力非正交 |
| A5 | 2e-6 | backward/LES | limitedLinearV 1 | 修正 + 网格/AMI | 物理高频 |

A3/A3.1 都不包含 `corrected` laplacian/snGrad，也不包含网格/AMI 修改；它们只验证“小 dt + BDF2 + 二阶有界对流 + 更紧的 PIMPLE/压力容差”。

### 10.5 已应用到 `_all_m3` 的 A3 / A3.1 修改

> 2026-11-18 00:42 按用户要求，把 `_all_m3` 从 A3（`dt=2e-6`、PIMPLE `2/3/1`）调整为 **A3.1**（`dt=5e-6`、PIMPLE `1/2/1`）。A3 原字典已备份为 `fvSolution.A3`、`controlDict.A3`；`fvSchemes` 不变。

**`system/fvSchemes`**

```foam
ddtSchemes
{
    default         backward;
}

divSchemes
{
    default         none;
    div(phi,U)      Gauss limitedLinearV 1;
    div((nuEff*dev2(T(grad(U))))) Gauss linear;
    div(meshPhi,p)  Gauss linear;
}
```

`gradSchemes`、`interpolationSchemes` 保持 `linear`；`laplacianSchemes` 保持 `Gauss linear limited 0.5`；`snGradSchemes` 保持 `limited 0.5`。

**`system/controlDict`**

```foam
deltaT          5e-06;
```

`adjustTimeStep no`、`maxCo 0.6`、`maxDeltaT 0.0002` 未改（`maxCo` 在 `adjustTimeStep no` 下不生效）；`endTime 0.1` 未改。A3 的 `deltaT=2e-6` 在 `controlDict.A3` 中。

**`system/fvSolution`**

```foam
PIMPLE
{
    momentumPredictor yes;
    correctPhi        yes;
    nOuterCorrectors  1;
    nCorrectors       2;
    nNonOrthogonalCorrectors 1;
}

p
{
    tolerance       1e-7;
    relTol          0.01;
}

pFinal
{
    $p;
    tolerance       1e-8;
    relTol          0.001;
}

pcorr
{
    tolerance       1e-5;
    relTol          0.01;
}

U
{
    tolerance       1e-7;
    relTol          0.01;
}

UFinal
{
    $U;
    relTol          0.01;
}
```

`relaxationFactors` 暂时保持 `"U.*" 1`。A3.1 的 `nOuterCorrectors 1` 回到 PISO 式；如果出现振荡，优先把 dt 降回 `2e-6`，而不是先加 p/U 松弛。

A3 / A3.1 与 A0 的完整 diff 可用：

```bash
cd /home/ubuntu/shared/openfoam_fwh_m4_all_m3/system
diff -u fvSchemes.A0 fvSchemes
diff -u fvSolution.A0 fvSolution
diff -u controlDict.A0 controlDict
diff -u fvSolution.A3 fvSolution
diff -u controlDict.A3 controlDict
```

### 10.6 预期、代价与验证

**预期：**

- A3.1（当前）：dt 从 1e-5 降到 5e-6，预计稳态 maxCo 约 3.2、启动段约 5；比 A3 的 dt 2e-6（maxCo 约 1.3）时间精度低，但成本约减半。如果 5–20 kHz wall 仍不降，再把 dt 降回 2e-6 做 A3。
- `backward` 比 Euler 更准、对高频略更阻尼；`limitedLinearV 1` 比 upwind 更准、数值耗散更小。
- 但升阶可能让 5–20 kHz 的已解析分量增加；**不要只用 wall OAP 是否下降判断成功**，还要看速度/压力谱、均值、质量流量、残差和网格/时间收敛性。
- 若 A3.1 的 wall 5–20k 仍约 0.14 Pa（当前 0.145 Pa），说明高频不是由一阶格式主导，需进入 A4/A5（`corrected`、网格/AMI、LES/DES）。
- 当前 target（§9.8）wall 5–20k ≤0.02 Pa，需要约 17 dB 下降；单靠 A3/A3.1 不太可能达到，它们是“排除格式/CFL 因素”的必要步骤。

**代价：**

- **A3.1（当前）**：dt 5e-6、`endTime 0.1` = 20,000 步；`PIMPLE 1/2/1` 估计约 **14–18 s/步**，约 **3.2–4.2 天**。
  - 到 0.03 s（6,000 步）约 **1.0–1.3 天**；
  - 到 0.05 s（10,000 步）约 **1.6–2.1 天**。
- **A3（备份）**：dt 2e-6、`endTime 0.1` = 50,000 步；`PIMPLE 2/3/1` 约 **17–25 s/步**，约 **10–15 天**。
- 短段稳定性测试可先跑 100–500 步；A3.1 下约 0.0005–0.0025 s，但 wall 高频统计不足以定量。

**运行：**

```bash
cd /home/ubuntu/shared/openfoam_fwh_m4_all_m3
./Allrun
```

或先只做分解和短段：

```bash
decomposePar -force
mpirun --oversubscribe -n 48 pimpleFoam -parallel
```

A3 使用新的 `libAcoustics.so`（2026-11-16 23:54），`fwhControl` 仍是 2 叶轮 + `laptop_wall` 7 patch。

### 10.7 后续

- A3 稳定后，再做 A4：`laplacian/snGrad` 改 `corrected` + `nNonOrthogonalCorrectors 2`；当前 skewness 5.58，需先确认不发散。
- 如果 A1–A4 的 wall 5–20k 都不降，优先修 1042 个偏斜面、加密 cover、检查 AMI 权重；`laminar` 下 5–20k 可能不是可解析物理量，必要时改用 LES/DES。
- 任何 A/B 都应固定分解、初始场和统计窗口；否则逐面 OAP 会有 0.1–0.2 dB 的“假差异”（见 §9.10 与叶轮单独对照）。

---

## 11. 叶轮 FW-H 后处理（2026-11-18）

本节记录**叶轮单独算例** `openfoam_fwh_m4` 的 FW-H 声压数据后处理：FFT、1/3 倍频程、A 计权和 PSD 修正。对象是单个麦克风的 `mic_pFluct`，不涉及 §5–§10 的 `laptop_wall` 法向、整机对比或 A3 格式测试；两者不要混用绝对级。

### 11.1 数据、分析窗口与结果

数据文件：

```text
/home/ubuntu/shared/openfoam_fwh_m4/acousticData/FwhImpellersFixedDelay-time.dat
```

两列：`Time [s]  mic_pFluct [Pa]`。当前文件已写到 `endTime = 0.1 s`：

| 项目 | 值 |
|---|---|
| 采样点数 N | 10000 |
| 时间范围 | 1e-5–0.1 s |
| 采样率 fs | 100 kHz |
| 整段频率分辨率 df | 10 Hz |
| Nyquist | 50 kHz |
| 首个非零样本 | 0.01002 s |
| 起始脉冲峰值 | 57.18 Pa @ 0.01008 s |

**稳态窗口**取 `t ≥ 0.01202 s` 到记录末端：首个非零样本后跳过 2 ms，避开 0.01008 s 的起始脉冲。该窗口是工程意义上的“后瞬态段”，不是严格统计平稳信号。

| 稳态窗口 | 值 |
|---|---|
| 时间范围 | 0.01202–0.10000 s |
| 采样点数 N | 8799 |
| 时长 T | 0.08798 s |
| df | 11.36 Hz |
| 脉动 RMS（去直流） | 0.04155 Pa |
| 峰值 | 0.277 Pa |

结果（当前完整数据）：

| 分析段 | OASPL 20 Hz–20 kHz | L_A 20 Hz–20 kHz | OASPL 全频带 | L_A 全频带 |
|---|---:|---:|---:|---:|
| 整段记录（含起始脉冲） | 74.24 dB | 70.98 dBA | 92.68 dB | 74.75 dBA |
| **稳态段（推荐）** | **59.41 dB** | **57.27 dBA** | **66.35 dB** | **57.59 dBA** |

稳态段的 1/3 倍频程在 **8 kHz** 附近有一个显著窄带峰：带级约 **57.45 dB**，A 计权后约 **56.31 dBA**，基本决定总级；PSD 峰值频率约 **7.3 kHz**。全频带 OASPL 比 20 Hz–20 kHz 高约 6.9 dB，是因为 **20–50 kHz 仍有约 65.3 dB** 的能量；A 计权把它压到约 46.1 dBA，所以全频带 L_A 只比 20–20 kHz 高 0.32 dB。

> 整段记录总级由 57.2 Pa 起始脉冲主导，不能代表叶轮稳态噪声；下文的总级默认指 **t ≥ 0.01202 s、20 Hz–20 kHz**。

### 11.2 OASPL 与 L_A 的定义和差异

两者都是“总声压级”，区别只在**频率计权**。

**OASPL（未计权）**：

```text
OASPL = 20 lg(p_rms / p_ref) = 10 lg( Σ_k p_k² / p_ref² )
p_ref = 20 μPa
```

把 20 Hz–20 kHz 内所有频率分量的声压能量直接相加，反映物理声压能量，单位 dB。

**L_A（A 计权总级）**：

```text
L_A = 10 lg[ Σ_k 10^((L_k + A(f_k)) / 10) ]
```

先对每个频率成分加 A 计权修正 `A(f_k)`，再按能量求和，单位 dBA。它模拟人耳对低频和极高频不敏感的特性，不能与未计权 OASPL 直接混用。

A 计权的关键值：

| 频率 | A(f) / dB |
|---:|---:|
| 20 Hz | −50.4 |
| 100 Hz | −19.1 |
| 1 kHz | 0.0 |
| 8 kHz | −1.15 |
| 20 kHz | −9.35 |

本稳态段的能量分布（PSD 积分）：

| 频段 | OASPL / dB | L_A / dBA |
|---|---:|---:|
| 20–500 Hz | 53.51 | 36.87 |
| 500–2000 Hz | 43.35 | 43.72 |
| 2–10 kHz | 57.61 | 56.89 |
| 10–20 kHz | 47.08 | 42.12 |
| 20–50 kHz | 65.30 | 46.07 |
| **20 Hz–20 kHz** | **59.41** | **57.27** |

所以本数据中：

- 20 Hz–20 kHz：OASPL 59.41 dB，L_A 57.27 dBA，相差 **2.14 dB**；8 kHz 峰在 A 计权下只衰减 1.15 dB，因此总级下降不多。
- 全频带：OASPL 66.35 dB，L_A 57.59 dBA，相差 **8.76 dB**；20–50 kHz 的强能量被 A 计权大幅压低。

**结论：评价人耳噪声/标准限值用 L_A（dBA）；分析物理声压能量或与 FW-H 面载荷对应时用 OASPL（dB）。**

### 11.3 A 计权算法（IEC 61672-1）

采用 IEC 61672-1 的解析式，1 kHz 归一化为 0 dB：

```text
R_A(f) = 12194² f⁴ /
         [ (f² + 20.6²)
           · sqrt((f² + 107.7²)(f² + 737.9²))
           · (f² + 12194²) ]

A(f) = 20 lg R_A(f) + 2.00     [dB]
```

`+2.00 dB` 使 `A(1000 Hz) = 0`。`f = 0` 时 `R_A = 0`，取 `A = −∞`（该 bin 不参与 A 计权求和）。

实现（`fft_aweight_analysis.py` 的 `a_weight_db`）：

```python
def a_weight_db(f):
    f2 = f * f
    num = 12194.0**2 * f2 * f2
    den = ((f2 + 20.6**2)
           * np.sqrt((f2 + 107.7**2) * (f2 + 737.9**2))
           * (f2 + 12194.0**2))
    out = np.full(f.shape, -np.inf)
    ok = f > 0
    out[ok] = 20.0 * np.log10(num[ok] / den[ok]) + 2.0
    return out
```

用法：逐谱线 `L_A,k = L_k + A(f_k)`，再按 `10 lg Σ 10^(L_A,k/10)` 求和。这与在时域对信号做 A 计权滤波后再求 RMS 等价（忽略滤波瞬态和数值误差）。

**注意**：A 计权的标准评价频带是 **20 Hz–20 kHz**。本文的“全频带 L_A”只是把解析式外推到 50 kHz 的参考值，不应作为标准评级；标准值取 20 Hz–20 kHz 那一列。

### 11.4 PSD 修正算法

#### 11.4.1 为什么要做 PSD 修正

直接画“每根谱线的 SPL”时，谱线带宽是 `df = fs/N`。同一个宽带信号，N 越大、df 越小，每根谱线的级越低；换个采样点数或补零，曲线就会整体平移，不能直接比较。PSD 把结果归一化成**单位带宽的功率密度**（Pa²/Hz），再做频带积分，因此带级和总级不随 N、df 改变。

#### 11.4.2 单边 PSD

对去直流后的信号 `x_n` 加窗 `w_n`：

```text
X_k = Σ_{n=0}^{N-1} w_n x_n e^(−i2πkn/N)
```

单边 PSD：

```text
S_k = 2 |X_k|² / (fs · Σ_n w_n²)     [Pa²/Hz]      (1 ≤ k < N/2)

S_0     = |X_0|²     / (fs · Σ w_n²)                (DC 不乘 2)
S_{N/2} = |X_{N/2}|² / (fs · Σ w_n²)                (Nyquist 不乘 2，N 为偶数时)
```

矩形窗 `w_n = 1`、`Σ w_n² = N` 时退化为：

```text
S_k = 2 |X_k|² / (fs · N)
```

它与幅值谱 `A_k = 2|X_k|/N` 的关系（内部 bin）是：

```text
S_k = A_k² / (2 · df)
```

实现：

```python
sw2 = np.sum(w * w)
psd = 2.0 * np.abs(X)**2 / (fs * sw2)
psd[0] *= 0.5
if n % 2 == 0:
    psd[-1] *= 0.5
```

#### 11.4.3 频带级、总级和 A 计权总级

PSD 积分给均方值，再换算为级：

```text
E_band = Σ_{f_k ∈ band} S_k · df

SPL_band = 10 lg(E_band / p_ref²)

E_total = Σ_k S_k · df

OASPL = 10 lg(E_total / p_ref²)

E_A = Σ_k S_k · df · 10^(A(f_k)/10)

L_A = 10 lg(E_A / p_ref²)
```

Parseval 校验：

```text
Σ_k S_k · df = (1/N) Σ_n x_n²
```

本数据的谱积分 RMS 与时域 RMS 差 **0.0 dB**，说明 PSD 归一化和窗功率修正一致。

#### 11.4.4 使用要点

- **宽带谱级**用 PSD（dB/Hz）比较，不随 N/df 平移。
- **离散单频**的单根谱线 PSD 峰值仍与 `df` 有关（`S_peak ∝ 1/df`）；比较单频时应比较**频带积分后的带级**，而不是单 bin 峰值。
- 矩形窗的 PSD 不需要额外 ENBW 修正；若换 Hann 等窗，用 `Σw²` 做功率归一化即可，但幅值谱的相干增益要用 `Σw` 单独处理。
- 记录前部的零样本会拉低整段平均功率；补零不能增加物理记录长度，也不能改善低频分辨率。绝对级应取实际信号窗口（本文取稳态段）。
- 本数据 `df = 11.36 Hz`，20 Hz 的 1/3 倍频程带宽只有约 4.6 Hz，带内不足 1 个 bin；**20–63 Hz 带级不可靠**，要定量需要 0.5–1 s 的记录（与 §9.10.5 的结论一致）。

### 11.5 输出文件与复现

分析脚本：

```text
/home/ubuntu/shared/openfoam_fwh_m4/acousticData/fft_aweight_analysis.py
```

依赖 `numpy` 和 `Pillow`。默认分析整段，`--plot-full` 让谱图显示整段；`--t-start` 和 `--suffix` 可另存其他起点/文件前缀：

```bash
cd /home/ubuntu/shared/openfoam_fwh_m4/acousticData
python3 fft_aweight_analysis.py FwhImpellersFixedDelay-time.dat --plot-full

# 例：从 0.01 s 起算，另存为 *_from0.01s_*
python3 fft_aweight_analysis.py FwhImpellersFixedDelay-time.dat \
    --t-start=0.01 --suffix=_from0.01s
```

主要输出：

| 文件 | 内容 |
|---|---|
| `FwhImpellersFixedDelay-time_fft_spectrum.csv` | `f, amplitude, SPL, A_weight, SPL_A, PSD, PSD_level, PSD_A_level` |
| `FwhImpellersFixedDelay-time_1_3oct.csv` | 整段 + 稳态 1/3 倍频程带级 |
| `FwhImpellersFixedDelay-time_spectrum.png` | SPL 谱（对数频率轴）+ 时域波形 |
| `FwhImpellersFixedDelay-time_psd.png` | 整段 PSD（dB/Hz） |
| `FwhImpellersFixedDelay-time_steady_time.csv` | 稳态时域：`Time_s, mic_pFluct_Pa, p_ac_Pa` |
| `FwhImpellersFixedDelay-time_steady_fft_spectrum.csv` | 稳态窄带谱（含 PSD 三列） |
| `FwhImpellersFixedDelay-time_steady_1_3oct.csv` | 稳态 1/3 倍频程带级 |
| `FwhImpellersFixedDelay-time_steady_spectrum.png` | 稳态 SPL 谱 + 时域波形 |
| `FwhImpellersFixedDelay-time_steady_psd.png` | 稳态 PSD（dB/Hz） |
| `FwhImpellersFixedDelay-time_steady_summary.md` | 稳态窗口、RMS、OASPL、L_A、PSD 峰值频率 |

### 11.6 本节结论

1. 叶轮单独算例的稳态窗口为 **0.01202–0.1 s**（跳过 0.01008 s 的 57.2 Pa 起始脉冲）；整段总级不能代表稳态噪声。
2. 稳态段 **OASPL(20 Hz–20 kHz) = 59.41 dB，L_A = 57.27 dBA**；全频带参考值 66.35 dB / 57.59 dBA。
3. 8 kHz 窄带峰是稳态谱的主分量；20–50 kHz 有强能量，但 A 计权后对总级贡献有限。
4. A 计权按 IEC 61672-1 解析式逐谱线修正；PSD 按 `2|X|²/(fs Σw²)` 归一化后用 `Σ S df` 求带级/总级，因而与采样点数 N、频率分辨率 df 无关（宽带部分）。
5. 低频 20–63 Hz 受当前 0.088 s 记录长度限制，带级不可用于定量结论；需要更长记录。

---

## 12. AMI 伪声：7.3 kHz 峰的真实来源（2026-11-23）

> 本节修正更早记录里"7285 Hz ≈ 73×100 Hz、73 叶"的解释。
> 数据与脚本：`/home/ubuntu/shared/openfoam_fanonly_steady_noise/hf_compare/`。

### 12.1 问题

`openfoam_fwh_m4_all_m1` 与 `openfoam_fanonly_steady_noise` 的 FW-H 谱上，7300 Hz 一直是 5–20 kHz 区间最强的单线
（all_m1 72.7 dB、fanonly_steady 45.3 dB @0.596 m），比 2 kHz 高约 30 dB。它落在 8 kHz 1/3 倍频程内，
是该带的主项，直接影响"5–20 kHz 台阶"的判断。之前的解释是"73 叶、73×100 Hz 的叶频"，本轮从三方面重查。

### 12.2 叶轮是 20 叶，不是 73 叶

直接解析 `constant/polyMesh` 的 faceCompactList（`PartSurface_impeller1`，113 933 个面）：

- 叶尖（r > 0.0297 m）的 5 445 个面在周向聚成 **20 个簇，间隔 18.0°**（±180° 被分支切开，算 1 个）；
- 中径处 40 个簇 = 20 片 × 压力面/吸力面（成对相差 3°）。

叶片数 N = 20，转速 100 rev/s，**BPF = 2000 Hz**。7300/2000 = 3.65 不是整数，7.3 kHz 不可能是叶频。

### 12.3 7300 Hz = 73 × 转频

对 7200–7400 Hz 做 0.25 Hz 细扫（0.02 s Hann 窗）：

| 算例 | f1 / Hz | 2f1 / Hz | f1 / 100 |
|---|---:|---:|---:|
| fanonly_steady | 7300.5 | 14600.8 | 73.00 |
| m4_m1 | 7300.0 | 14603.5 | 73.00 |
| m4_all_m1 | 7299.8 | 14602.8 | 73.00 |

三个算例的几何、壁面数、麦克风距离都不同，频率却一致到 1 Hz，说明它锁在转子上，是 73 次/转。

### 12.4 AMI 权重误差同样是 73 次/转

取 `log.pimpleFoam` 每步的 `AMI: Patch source sum(weights) max:` 序列：

- 按一转 1000 步折叠，3 转之间的残差 **1e-17**，即权重是一转相位的纯函数（纯几何量，与流场无关）；
- 折叠后的阶次谱：**73 阶占 93% 的功率**，谐波 146 / 219 / 292 的幅值比为 1 : 0.24 : 0.10 : 0.06；
- 73 阶幅值 RMS 0.087（= 平均权重的 7.1%，峰峰值 27%）；
- 峰值频率 7299.2–7299.3 Hz，与声学 7300 Hz 相差 0.01%。

机理：`cyclicAMI` 两侧网格相对滑动，重叠面积（权重）随转角周期性变化；通过界面的质量/动量通量因此带上同频误差，
压力场出现 7300 Hz 分量，再由 Farassat 1A 辐射出去。

![7.3 kHz 的 AMI 来源](docs/figures/tone73_origin.png)

### 12.5 三算例对照：换掉 AMI 后 7.3 kHz 消失

`fanonly_transient`（4.43 M 网格、多面体 AMI、matchTolerance 1e-2 + lowWeightCorrection 0.3，窗口 0.0649–0.0849 s，
即第 8.5 转处的 2 转）与 `fanonly_steady`（3.07 M、quad AMI、matchTolerance 1e-3，窗口 0.0700–0.0900 s）
是同一风扇、几乎同一麦克风位置（0.596 m / 0.595 m）。transient 的 2 ms RMS 已呈严格的一转（10 ms）周期，
说明它已进入极限环，不是一个仍在演化的瞬态。

| 指标 | fanonly_steady | fanonly_transient | all_m1 |
|---|---:|---:|---:|
| 7.3 kHz 峰 / dB | **45.3** | **0.9** | 72.7 |
| 5.1 kHz 峰 / dB | 14.7 | **44.9** | 42.1 |
| >20 kHz 能量占比 | 0.72 | **0.08** | 0.42 |
| AMI 权重的优势阶 | 73, 146, 219 | **51, 50, 52, 102** | 73, 146, 219 |
| AMI 主阶功率占比 | 93 % | 12 % | 93 % |

阶次与声学峰 1:1 对应：73×100 = 7300 Hz（steady / all_m1），51×100 = 5100 Hz（transient）。
7.3 kHz 在 transient 里消失，同时 5.1 kHz 出现。

![三算例 SPL 对比](docs/figures/three_cases.png)

### 12.6 为什么只有规整网格产生窄带伪声

| 项 | fanonly_steady / all_m1 | fanonly_transient |
|---|---|---|
| AMI 面类型 | 100 % quad | 99.6 % polygon（quad 仅 1 570） |
| 全网格 faces/cell | 3.28 | 4.95 |
| 面内边方向在 x/z 轴 ±3° 内 | **88.7 %** | **7.0 %** |
| 面面积变异系数 | 0.09 | 0.28 |
| 交界面两侧初始点集 | 同一套点，max Δp = 0 | 同一套点，max Δp = 0 |
| 主阶功率占比 | 93 % | 12 % |
| 超过主阶 10 % 的阶次数 | 1 | 18 |
| 超过主阶 1 % 的阶次数 | 3 | 136 |

"初始严格对齐"两边都成立，**差别在规整性**：矩形界面所有面同相、周期性出错，相干叠加得到窄带高 Q 的伪声；
多面体界面各面的周期和相位不同，互相抵消，误差被摊成宽带，单阶幅度小。

![AMI 规整性与误差谱](docs/figures/ami_regularity.png)

### 12.7 有效结论

1. **7300 Hz 是 AMI 伪声，不是叶频**；"73 叶"的说法作废。凡包含该界面的算例（m1–m7、all_m1、fanonly_steady），
   做 5–20 kHz 分析时应先剔除 73 阶梳（7.3 / 14.6 / 21.9 kHz），再讨论"台阶"。
2. 真实叶频族是 20 叶的 2 / 4 / 6 / 8 / 10 kHz；10 kHz 在细网格 transient 中被解析出来（50.7 dB，比 steady 高 25 dB）。
3. `fanonly_transient` 把 >20 kHz 的假能量从 72 % 压到 **8 %**，是目前最实质的改善；代价是误差摊成 5.1 / 10.4 kHz 一组伪声。
4. 判断一个 FW-H 结果是否有 AMI 伪声，最快的判据是 `sum(weights)` 序列在转子阶次上的集中度：
   单阶 > 90 % 即窄带伪声，且"阶次 × 100 Hz"就是伪声频率。
5. 更正一条此前的说法：transient 的"平均 Σw = 1.98"是**逐面 max 权重**的时间平均，不是 patch 平均；
   三例的 patch 平均分别为 1.0002 / 1.0006 / 1.0003，全局归一化是正常的。1.98 只说明最差的那个面重叠了约两倍面积，
   配合 125 个权重小于 0.3 的面，说明该界面的**局部**质量差。

### 12.8 待办

1. 修 transient 的 AMI 局部质量：收紧 `matchTolerance`（1e-2 → 1e-3）、评估 `lowWeightCorrection 0.3` 的影响，
   或改成 geometric match；修好后 51 阶伪声应下降。
2. 做"同网格、只换 AMI 类型"的对照，把规整性从网格密度（3.07 M → 4.43 M）里分离出来。
3. 之后再把 7 个壁面加回，量化壁面与 AMI 各自的贡献。

### 12.9 复现

| 脚本 | 作用 |
|---|---|
| `hf_compare/blade_count.py` | 从 polyMesh 数叶片（得 20 叶） |
| `hf_compare/tone73_origin.py` | AMI 权重阶次谱与声学谱对照 |
| `hf_compare/compare_three_cases.py` | 三算例频带/阶次对比 |
| `hf_compare/ami_regularity.py` | AMI 面规整性与权重误差谱 |
| `hf_compare/mesh_character.py` | AMI 面类型、面积、初始对齐检查 |

图：`docs/figures/`（`tone73_origin.png`、`three_cases.png`、`ami_regularity.png`、`spl_compare_big.png`）。
`spl_compare_big.png` 里另有 **m4_m1（2 叶轮、无壁面，窗口 0.0288–0.0488 s）** 与 all_m1 同一麦克风，
两例只差 7 个壁面，可直接读出壁面贡献：5–10k +16.1 dB、10–20k +27.8 dB、20–50k +10.6 dB。

---

## 13. 消除 AMI 旋转数值噪声的建议（2026-11-25）

> 依据第 12 节的测量：7.3 kHz 是 `cyclicAMI` 插值权重的 73 次/转几何误差，不是叶频。
> 本节给出改进路线。目标可量化：把"单阶相干、幅度 7 %"的误差压成"轴对称、可被 pcorr 吸收"，
> 或把它移到关注频段之外，而不是追求零误差。

### 13.1 目标与判据

两条判据必须同时看：

1. `AMI: Patch source sum(weights)` 的阶次集中度：单阶功率占比从 **93 % 降到 < 10 %**；
2. 同一算例的 5–20 kHz 谱：被污染的峰（7.3 k / 14.6 k）同步下降，而 2 / 4 / 6 / 8 kHz 的 BPF 族基本不变。

只看第 2 条，容易把"换了网格、声源本身变小"误判成"AMI 修好了"。

### 13.2 要针对的具体缺陷

| 观测 | 数值 | 含义 |
|---|---|---|
| 权重误差与流场无关 | 按转折叠残差 1e-17 | 纯几何量，改求解器设置无效 |
| 权重的 73 阶幅值 | RMS 0.087 = 平均权重的 7.1 %，峰峰值 27 % | 误差本身很大 |
| 逐面 max 权重 | steady 1.22 / transient 1.98（理想 1） | 局部重叠差，最差面重叠约两倍面积 |
| 界面位置 | 过轴薄圆盘，r 从 0.0001 到 0.0302 m | 轴附近面片退化 |
| 界面外缘 | r = 0.0302 m，叶尖 0.0300 m，间隙 0.2 mm | 正好切在叶尖间隙/尾迹里 |
| 两侧点集 | 完全相同，max Δp = 0 | 不是"对不齐"，是"滑动"本身 |

### 13.3 第一层：界面几何与网格（最有效，需重做网格）

| 措施 | 为什么有效 | 代价 |
|---|---|---|
| 旋转域改成**圆柱**，AMI 是 r = const 的圆柱面，不再过轴 | 去掉轴附近的退化面（max 权重 1.3–2.0 很可能来自它们） | 重做 CGNS 分区/网格 |
| 界面外移到 r ≈ 0.035（叶尖外 3–5 mm） | 避开叶尖泄漏涡与尾迹，那里压力脉动梯度最大 | 同上 |
| 界面网格**角向等分、轴对称** | 各面误差只随转角变化、不随周向位置变化 → 误差轴对称，`correctPhi`/pcorr 的全局质量修正能吸收 | 同上 |
| 界面附近避免高拉伸/畸形面 | 权重和与面积守恒对畸变最敏感 | 网格质量工作 |

核心论点：**非轴对称的误差是"绕轴旋转的声源"，pcorr 无法修正；轴对称的误差是"整体呼吸"，pcorr 可以吸收。**
所以界面网格的轴对称性是关键。

### 13.4 第二层：AMI 设置与求解器（不改网格可试）

- `matchTolerance`：steady 1e-3、transient 1e-2 → 收紧到 **1e-6**。两侧点集本来就相同，收紧不会有害，但也不是主因。
- `lowWeightCorrection 0.3`：低于阈值的面改用本单元值（等价零梯度），**不是补权**；该面通量直接归零。
  匹配质量做好后应关掉（见第 14.2.5 节的源码依据）。
- AMI 方法：默认 `faceAreaWeightAMI`；界面只部分覆盖时试 `partialFaceAreaWeightAMI`；
  能做成共形时 `directAMI` 的权重恒为 1（v2412 的具体可选项以实际版本为准）。
- 求解器：`correctPhi yes` 已开（正确）；可加 `nNonOrthogonalCorrectors 2`、收紧 pcorr 的 tolerance。
  但 pcorr 只保**全局**质量，周向不均匀的误差它管不了。

### 13.5 不建议做的

- **减小时间步**：`_all_m3`（dt = 5e-6）的 7.3 kHz 仍有 72.1 dB，与 dt = 1e-5 基本相同 → 不是时间离散问题。
- **对 p 加低通**：7.3 kHz 在 8 kHz 带内、紧邻 20 叶 BPF 的 6 k / 8 k 谐波，低通会连真实成分一起杀掉。

### 13.6 后处理（治标）

污染阶次是确定的，可在 FW-H 之前对 p 做**只在污染阶次的窄带 notch**（7.3 k ± 50 Hz、14.6 k ± 50 Hz），
或在谱上标注剔除。两个注意点：

- 必须先用权重阶次诊断确认污染阶次（折叠到一转 → 阶次谱 → 单阶功率占比 > 90 %）；
- 小心碰撞：73 × 3 = 219 与 20 叶第 11 次谐波 220 只差 100 Hz，notch 219 会误伤 22 kHz 的 BPF 谐波。

### 13.7 建议的验证顺序

1. 改界面几何（圆柱 + 外移 + 角向等分），跑 2–3 转；
2. 看 `sum(weights)` 的阶次集中度是否从 93 % 掉到 < 10 %；
3. 再看 5–20 kHz 谱：7.3 k 降、2/4/6/8 k 基本不变，才算成功；
4. 若阶次集中度降了但峰还在，说明还有别的通路（例如叶轮面的棋盘噪声），再单独查。

### 13.8 最小行动

如果只能做一件事：**把界面从"过轴的薄圆盘"改成"叶尖外的圆柱面"，并让界面网格角向等分。**
这一条同时解决轴附近退化面、切进叶尖间隙、误差非轴对称三个问题，是最可能一次见效的改动。

---

## 14. AMI / NCC 旋转噪声：官方文档与文献调研（2026-11-26）

> 承接第 12、13 节。本节只记录可核实的官方文档与公开文献结论，以及它们对本算例
> （ESI v2412 + libAcoustics）的适用性。

### 14.1 结论摘要

1. **AMI 的旋转噪声源于非守恒**，这是官方定性：AMI/ACMI 是插值方法，两侧通量不保证守恒，压力方程因此解不干净。
2. 官方给出的替代是 **NCC（Non-Conformal Coupling）**：在两侧面交线处生成新面、两侧共用同一套面，守恒由有限体积离散本身保证。
3. 移动 NCC 界面的噪声有专门开关：PIMPLE 的 **`correctMeshPhi yes`** + 一个宽松容差的 `MeshPhi` 求解器。官方原话：不修正这些通量会导致压力解出现噪声。
4. 文献层面有两条：**非共形界面通量重构 + RBF 鬼胞**（针对声学，能做到界面不产生虚假声波）；以及 **Overset vs AMI** 的对比——AMI 压力场更平滑、音调更清晰，Overset 宽带噪声更高。
5. 对本算例（ESI v2412）：NCC 在 openfoam.com 分支不可用，只能走"界面几何改造 → 调参 →（必要时）自研界面处理"。

### 14.2 OpenFOAM 官方文档

#### 14.2.1 AMI 与非守恒

CFD Direct 对 NCC 的公告（2022-05-18）指出：AMI/ACMI 用插值把一侧的量表示成另一侧的加权和，插值速度产生的体积/质量通量不保证守恒，两侧会出现"流出 ≠ 流入"的失配；这会破坏压力方程（不可压闭域里误差绕着域转、找不到出口），并在需要有界性的场景（多相）引发不稳定。其通道算例中 AMI 的守恒误差约 0.1 %，且收敛后不归零；NCC 可忽略。

链接：<https://cfd.direct/openfoam/free-software/non-conformal-coupling/>

#### 14.2.2 NCC 的守恒机制

NCC 先把一侧 patch 投影到另一侧、在重合面的交线处生成新面，这些面同时属于两侧的 FV 网格；网格因此是闭合的（每个单元的面法向和为 0），守恒由标准 FVM 离散保证，而不是靠加权去凑。

#### 14.2.3 移动 NCC 的噪声与 correctMeshPhi

官方用法文档原文：如果耦合面不能完全贴合网格运动，不修正这些通量会在压力解里产生噪声；用 PIMPLE 的 `correctMeshPhi` 开关修正，并给 `MeshPhi` 配一个宽松容差的 smooth 求解器（误差只需被摊开耗散，守恒与解析精度无关）。

```
solvers
{
    MeshPhi
    {
        solver    smoothSolver;
        smoother  symGaussSeidel;
        tolerance 1e-2;
        relTol    0;
    }
}
PIMPLE
{
    correctMeshPhi yes;
}
```

流程：`createBaffles` → `splitBaffles` → `createNonConformalCouples`（生成零面的 `nonConformalCyclic` patch）；
字段边界用 `#includeEtc "caseDicts/setConstraintTypes"`；全重叠界面用 `movingWallSlipVelocity` / `slip` + `fixedFluxPressure`。

工具源码：<https://cpp.openfoam.org/v13/createNonConformalCouples_8C_source.html>；
patch 类：<https://cpp.openfoam.org/v11/classFoam_1_1nonConformalCyclicPolyPatch.html>。

#### 14.2.4 分支差异

- **openfoam.org（Foundation）**：v11 起移除 `cyclicAMI`，改用 `nonConformalCyclic` + `createNonConformalCouples`；`correctMeshPhi` 在这个分支上。
- **openfoam.com（ESI）**：v2412 仍是 `cyclicAMI`（本算例用的就是这个分支），公开文档中未见 `createNonConformalCouples`。

迁移成本：libAcoustics 当前按 v2412 构建，换分支需要重新适配库的 API。

#### 14.2.5 lowWeightCorrection 的真实语义（更正第 13.4 节）

按源码（`cyclicAMIPolyPatch.C` / `AMIInterpolation.C`，ESI v2506 与 Foundation 9），`lowWeightCorrection` 默认关闭（-1）；
设正值后，**权重和低于阈值的面不再使用邻居插值值，而改用本单元的值**，等价于该面变成零梯度——**不是重新分配权重**。
它只适合"少数面偶尔失去重叠"，不能修复不匹配的两侧。

链接：<https://cfdpilot.com/openfoam-cyclicami>

### 14.3 公开文献

| 文献 | 做法 | 与本文相关的结论 |
|---|---|---|
| S. Le Bras, H. Deniau, C. Bogey, *A flux reconstruction technique for non-conforming grid interfaces in aeroacoustic simulations*, AIAA 2016-2972 / IJNMF 2019 | 非共形界面**通量重构**：非中心格式 + 鬼胞，鬼胞值用**径向基函数（RBF）**局部无网格插值 | 二维涡对流与混合层："no significant spurious acoustic waves"；面向高阶低耗散声学格式 |
| J. Hua, V. Golubev, A. Lyrintzis, R. Mankbadi, *A Comparative Study of Overset and AMI Methods for Propeller Noise Prediction*, VFS Forum 82 (2026) | OpenFOAM 中 Overset vs AMI，五叶螺旋桨，DDES + FW-H | AMI 压力场更平滑、音调更清晰、远场 SPL 更贴实验；Overset 因插值宽带噪声更高，首阶 BPF 误差达 22.5 dB（AMI 5.7 dB） |
| OpenFOAM bug #887 | — | 标题即 "Conservativity Problem of AMI-Interpolation"（页面 403，未读正文，仅作线索） |

链接：<https://hal.science/hal-02352878>、<https://onlinelibrary.wiley.com/doi/10.1002/fld.4767>、
<https://proceedings.vtol.org/82/proceedingsPaper?paper=281>

### 14.4 对本算例的路线图

| 路线 | 内容 | 有效性 | 代价 |
|---|---|---|---|
| A | 界面几何改造：圆柱、外移 3–5 mm、角向等分（第 13.3 节） | 最直接，不依赖分支 | 重做网格 |
| B | ESI 内调参：matchTolerance 1e-6、慎用 lowWeightCorrection、correctPhi 已开 | 有限，压不住 7 % 的几何误差 | 低 |
| C | 切 Foundation v11+：NCC + `correctMeshPhi` | 官方推荐，守恒天然成立 | 需适配 libAcoustics；NCC 自身插值噪声需复核 |
| D | RBF 鬼胞通量重构（Le Bras 路线） | 对声学最对症 | 要改求解器/插值模块 |
| E | Overset | 不推荐 | 文献显示宽带噪声更差 |

性价比顺序：**A → C → D**；B 只能把最差面的权重从 1.98 拉回接近 1，不改变 73 阶这个事实。

### 14.5 落地检查清单

1. **守恒基线**：算进出口流量差随时间的变化。AMI 通常停在约 0.1 % 不归零——这条曲线就是"非守恒"的直接证据，也是改造前后的对比基线。
2. 若走 NCC：`createNonConformalCouples` → `setConstraintTypes` → `correctMeshPhi yes` + `MeshPhi` 求解器。
3. 验收仍用第 13.1 节的双判据：`sum(weights)` 单阶功率占比 93 % → < 10 %，且 2/4/6/8 kHz 的 BPF 族不变。
4. 新增第 4 条判据：进出口流量差的平台值应从 ~0.1 % 降到数值噪声量级。

### 14.6 与第 13 节的关系

- 第 13 节给的是"在现有 ESI 分支上能做的事"（几何 + 调参 + 后处理）；
- 本节补充"换机制"的两条路（NCC、RBF 界面重构）及其代价；
- 第 13.4 节关于 `lowWeightCorrection` 的表述按 14.2.5 更正。

---

## 15. AMI 权重参数的影响与可消除性（2026-11-26）

> 问题：能否从 pimpleFoam 的 `fvSolution`、`fvSchemes` 与 libAcoustics 的声学提取三个维度，
> 消除 AMI 权重参数带来的数值噪声？
> 结论先说：**不能消除误差源，只能压低它的压力响应或事后剔除。**

### 15.1 结论

1. 权重误差在**面通量**层面进入方程，位于线性求解器之前。`fvSolution` / `fvSchemes` 改的是"方程怎么解"，
   不是"通量错多少"，因此只能改变响应幅度（1–3 dB 量级），不能消除。
2. `fvSchemes` 在本问题的频段（5–20 kHz）几乎没有可用操作：7.4 kHz、dt = 1e-5 时 ωΔt = 0.465，
   Euler 的幅值因子 ≈ sinc(0.233) = 0.991，即 **−0.08 dB**。
3. libAcoustics **没有滤波钩子**：`cleanFreq` 是清理过期 retard-time 数据的节拍（内存管理），不是滤波器；
   `interpolationScheme` 的 cell / cellPoint 两种采样此前实测逐点差 4e-8 Pa。
4. 真正能"消除"的只有两条：改界面几何（第 13 节）或换 NCC（第 14 节）；后处理只能"剔除"，不能"还原"。

### 15.2 哪些参数真的改变权重误差

三个多面体算例（同一风扇、同一麦克风位置）只改了界面网格与 AMI 设置：

| 算例 | 界面面数 | matchTolerance | lowWeightCorrection | 权重主阶 | 声学峰 | 峰位 dB @1 m |
|---|---:|---:|---|---:|---:|---:|
| transient v1 | 416 961 | 1e-2 | 0.3 | 51 | 5097 Hz | 37.2 |
| poly_v2 | 298 710 | 1e-2 | 0.3 | 52 | 5197 Hz | 36.4 |
| poly_v3 | 301 712 | **1e-3** | 无 | **74** | 7396 / 7496 Hz | 30.7 |
| steady / all_m1（quad 界面） | 412 644 | 1e-3 | 无 | 73 | 7296 Hz | 40.8（steady） |

三条结论：

- **主阶由界面网格决定**，不是由 tolerance 决定：tolerance 从 1e-2 收到 1e-3，只是把阶次从 52 换成 74，
  伪声并没有消失（v3 的 7.4 k 峰仍比本地底噪高 27.5 dB）；
- 权重主阶与声学峰位一一对应（阶次 × 100 Hz），这条 1:1 关系在四个算例上都成立；
- 伪声电平与"权重误差幅度 × 界面面积 × 传播"有关，单看总级无法比较（见 15.6 的占比）。

### 15.3 fvSolution：唯一有实质操作空间的地方

poly_v3 现状：`nOuterCorrectors 2`、`nCorrectors 2`、`nNonOrthogonalCorrectors 1`、`pcorr tolerance 1e-2`。
日志里能看到 pcorr 没有解完：

```
Solving for pcorr, Initial residual = 1,        Final residual = 0.0087   (9 iters)
Solving for pcorr, Initial residual = 0.000392, Final residual = 0.000392 (0 iters)  <- 因 3.9e-4 < 1e-2 直接退出
```

即通量误差只被修正到 **~0.9 %**，第二次调用零迭代。AMI 的通量误差正是靠 pcorr 投影成压力修正的，
这一步没解完，界面附近的压力误差会留下。

| 改动 | 现状 | 理由 | 预期 |
|---|---|---|---|
| `pcorr tolerance` 1e-2 → **1e-8** | 1e-2 | 让第二次 pcorr 真正迭代（当前 3.9e-4 直接退出） | 最值得先试，成本低 |
| `nNonOrthogonalCorrectors` 1 → **2** | 1 | AMI 界面面非正交，多一次修正压低界面压力误差 | 小 |
| `nOuterCorrectors` 2 → **3** + `consistent yes` | 2 | 同一时间步内多轮 p-U 耦合，把界面通量误差摊得更开 | 1–3 dB 量级 |

**不要指望**：减小时间步。`_all_m3`（dt = 5e-6）的 7.3 kHz 仍有 72.1 dB，与 dt = 1e-5 基本相同。

### 15.4 fvSchemes：本频段基本无效

| 项 | 现状 | 分析 | 预期 |
|---|---|---|---|
| `ddtSchemes` | Euler | 7.4 kHz、dt=1e-5 → ωΔt = 0.465，幅值因子 sinc(0.233) = 0.991（−0.08 dB） | 换 backward 最多 0.1 dB |
| `div(phi,U)` | upwind | 换 linear 会减小数值耗散、让界面通量误差更明显；且改变叶片载荷，不能单独归因 | 通常更差 |
| `div(meshPhi,p)` | Gauss linear | 把网格通量误差直接带进压力方程，没有更优离散可选 | — |
| `snGrad/laplacian` | limited 0.333 | 只影响界面附近非正交误差，属"响应"层面 | 可试，收益不可控 |

一句话：5–20 kHz 内格式误差都在 1 dB 量级，不是主要因素。

### 15.5 libAcoustics 声学提取：没有滤波接口

| 参数 | 实际作用 | 对 7.4 kHz 的影响 |
|---|---|---|
| `cleanFreq` | `fwhFormulation.C:212` 的 `fwhProbeI_ % cleanFreq_` 判断，控制**清理过期 retarded-time 数据**的节拍（内存管理） | 无 |
| `interpolationScheme` cellPoint / cell | 表面采样插值；P0-1 实测两种设置逐点差 4e-8 Pa | 无 |
| Farassat 1A 导数（BDF2） | 相对理想微分的增益在 7.4 kHz 约 **+0.6 dB**；换 CD4 对 >20 kHz 降 9–12 dB，对 7.4 kHz 只差零点几 dB | ≤1 dB |

真正有效的是**给库加钩子**：在 FW-H 积分前对 p 做"只针对 AMI 阶次"的梳状带阻（P0-3 式开关）。
注意不能用低通——7.3 kHz 在 8 kHz 带内，低通会连 6 k / 8 k 的 BPF 谐波一起杀掉。

不改库时，只能在拿到 p′ 之后后处理剔除。**代价是可量化的**：

| 算例 | 原 OASPL @1 m | 去掉 AMI 窄带后 | 差 |
|---|---:|---:|---:|
| transient v1（51 阶） | 48.1 | 47.2 | −0.9 dB |
| poly_v2（52 阶） | 41.0 | 36.2 | −4.8 dB |
| poly_v3（74 阶） | 36.1 | 29.7 | −6.4 dB |

即 poly_v2/v3 的"总级"里有 5–6 dB 是 AMI 伪声，而 v1 只占 0.9 dB。这也解释了为什么
v2/v3 看起来更安静、但谱更像单根尖峰——它们的总级本来就不高，伪声占比反而更大。

### 15.6 建议的实验矩阵

| # | 改动 | 代价 | 判据 |
|---|---|---|---|
| 1 | `pcorr` tol 1e-8 + `nNonOrth` 2 + `nOuter` 3 | 一次短跑（2–3 转） | 7.4 k 峰降多少 dB |
| 2 | `ddt` Euler → backward | 同上 | 预期 < 0.2 dB（验证性） |
| 3 | 后处理 notch（不动求解器） | 零 | 直接得到"去 AMI"的谱与 OASPL |

实验设计的关键：**AMI 权重谱是所有求解器改动都不会改变的对照量**。如果改了设置后 7.4 k 峰明显下降，
而权重谱完全不变，说明压低的是"耦合效率"而不是"误差源"——两者必须分开报告。

### 15.7 一句话总结

- **能消除的**：界面几何（第 13 节）或 NCC（第 14 节）；
- **能压低的**：`pcorr` / `nNonOrthogonalCorrectors` / `nOuterCorrectors`，量级 1–3 dB；
- **只能剔除的**：给 libAcoustics 加 notch，或后处理；
- **不能指望的**：改 ddt / 对流格式（< 1 dB）、改 dt、调 `cleanFreq`。

---

## 16. poly_v4、NCC 迁移与家族定量对比（2026-11-27 → 11-29）

本节把第 12–15 节的“AMI 权重误差是伪声源”从定性推到**定量闭环**：同一套几何/麦位/容差下，
只换界面网格类型（quad → 多面体），再把整机从 v2412 + AMI 迁到 OF-14 + NCC，
用统一的 1 m 归一、A 计权与权重阶次谱给出可比的数。

### 16.1 参与对比的算例

| 算例 | 网格 | 界面 | matchTolerance | lowWCorr | 转数 | 麦距 |
|---|---|---:|---:|---:|---:|---:|
| steady | 3.07 M quad | AMI 412 644 | 1e-3 | — | 10 | 0.595 m |
| v1 | 4.43 M quad | AMI 416 961 | 1e-2 | 0.3 | 8.5 | 0.596 m |
| v2 | 3.23 M poly | AMI 298 710 | 1e-2 | 0.3 | 4.0 | 0.596 m |
| v3 | 3.22 M poly | AMI 301 712 | 1e-3 | — | 4.6 | 0.596 m |
| **v4** | 3.29 M poly | AMI 327 809 | 1e-3 | — | 7.0 | 0.596 m |
| m4_m1 | 6.11 M | AMI 412 644 | 1e-3 | — | 5.0 | 0.174 m |
| all_m1 | 6.11 M | AMI 412 644 | 1e-3 | — | 6.0 | 0.174 m |
| **of14** | 6.11 M | **NCC 397 619×2** | — | — | 2.5 | 0.596 m |

所有算例：omega = 628.318530717959（100 rev/s），20 叶 → 真实 BPF = 2 kHz。

### 16.2 权重质量：多面体界面把误差压到 0.47 %

| 算例 | 源面 Σw 标准差 | Σw 范围 | 目标面最差覆盖 | 主阶（功率占比） |
|---|---:|---:|---:|---|
| steady（quad） | **7.36 %** | 0.950–1.337 | 0.303 | **73**（62 %，边带 72/74） |
| v1 | ~6 % | 0.950–2.017 | 0.622 | 51 |
| v2 | — | — | **0**（80 % 步数） | 52 |
| v3 | **7.08 %** | 0.950–1.717 | 0.246 | **74**（28 %） |
| **v4** | **0.47 %** | **0.980–1.020** | **0.969** | **361**（52 %，3 步抖动） |

三个要点：

1. quad 界面 100 % 四边形 → 权重误差是**绕轴的强相干函数**，主阶 73 占 62 % 功率；
2. 多面体界面（v2/v3）权重误差降到 7 % 量级，但主阶仍是低阶（52/74），且 v2 出现**零覆盖**；
3. v4 的界面误差再降 15 倍（0.47 %），主阶移到 **361**——这是每步重算权重的 3 步周期抖动，
   已在 7 转数据上稳定复现，不是统计噪声。

### 16.3 poly_v4 声学：5–20 kHz 没有伪 BPF

窗口 0.0387–0.0687 s（3 转，df = 33 Hz），@1 m：

| 指标 | poly_v4 |
|---|---:|
| OASPL 20–20 k | **28.7 dB** |
| L_A 20–20 k | **23.8 dBA** |
| 1–5 k / 5–10 k / 10–20 k / 20–50 k | 12.5 / 20.0 / 27.8 / 35.7 |
| 中位底噪 | 3.6 dB |
| 7.4 kHz（240 Hz 带） | **2.7 dB**（= 底噪） |
| >20 kHz 能量占比 | 0.84 |

- 5–20 kHz 里最高的 bin 只有 13.4 dB（比底噪高约 13 dB），相邻 bin 10–12 dB，是宽带起伏不是单音；
- 20–50 kHz 是 14–16 dB 的宽带平台；
- 权重序列与声压在 36.1 kHz 的相干仅 0.07，即“权重主阶没有对应的声学线”。

### 16.4 同几何对比一：steady（quad）vs poly_v4

同一风扇/机壳/麦位/容差，只换界面网格类型：

| @1 m | steady（quad） | poly_v4 | Δ |
|---|---:|---:|---:|
| OASPL | 45.7 | 28.7 | **−17.0** |
| L_A | 42.6 | 23.8 | **−18.8** |
| 1–5 k | 21.6 | 12.5 | −9.1 |
| 5–10 k | 41.5 | 20.0 | **−21.5** |
| 10–20 k | 43.6 | 27.8 | −15.8 |
| 20–50 k | 49.7 | 35.7 | −14.0 |
| 7.3 kHz | **38.5** | 2.7 | **−35.8** |

7.3 kHz 掉的 35.8 dB 与权重主阶（73 阶 × 100 Hz）严格对应；但 20–50 kHz 只降 14 dB，
说明多面体界面压掉的是“伪音”，高频宽带底仍有相当部分残留。

### 16.5 同几何对比二：poly_v3 vs poly_v4

| @1 m | v3 | v4 | Δ |
|---|---:|---:|---:|
| OASPL | 36.1 | 28.7 | −7.5 |
| 5–10 k | 34.1 | 20.0 | **−14.2** |
| 10–20 k | 31.6 | 27.8 | −3.8 |
| 20–50 k | 34.8 | 35.7 | +0.9 |
| 7.4 kHz | **30.7** | 2.7 | **−27.8** |

v3 与 v4 的差别只在界面网格（301 712 vs 327 809 面，同容差），权重 std 7.08 % → 0.47 %，
声学上就是 7.4 kHz 伪音消失、5–10 k 降 14 dB，其余频带基本不变。

### 16.6 家族 A 计权总表（1 m）

| 算例 | OASPL | **L_A** | A 计权惩罚 | A 计权峰值带 |
|---|---:|---:|---:|---:|
| steady | 45.7 | 42.6 | −3.1 | 8 kHz |
| v1 | 48.1 | 46.2 | −1.9 | 10 kHz |
| v2 | 41.0 | 40.2 | −0.8 | 5 kHz |
| v3 | 36.1 | 34.0 | −2.0 | 8 kHz |
| **v4** | 28.7 | **23.8** | **−4.8** | **16 kHz** |
| m4_m1 | 42.5 | 41.6 | −0.9 | 8 kHz |
| all_m1 | 61.7 | 58.9 | −2.8 | 8 kHz |
| of14 | 31.2 | 30.4 | **−0.9** | 2 kHz |

“A 计权惩罚”= L_A − OASPL，直接反映高频占比：v4 的 −4.8（能量在 20–50 k 数值尾巴）最大，
m4_m1 / of14 的 −0.9（能量落在 5–20 k，A≈0）最小。v4 是唯一 A 计权峰值落在 16 kHz 的算例，
其余都停在 5/8/10 kHz（伪音所在带）。

### 16.7 NCC 迁移：all_m1（v2412 + AMI）→ all_m1-of14（OF-14 + NCC）

改动要点（详见算例 `README.md`）：OF-14 移除 `cyclicAMI`，改为在**并行分解之后**用
`createNonConformalCouples` 建两对 NCC（829 066 / 829 078 couplings，coverage 1/1/1），
`multiSolidBody` 驱动两个 cellZone，`correctMeshPhi` 打开。96 ranks 约 22 s/步；
每步重求交，projected fraction 0.15–0.59（<1）。

| @1 m | all_m1（AMI） | of14（NCC） | Δ |
|---|---:|---:|---:|
| OASPL | 61.7 | **31.2** | **−30.5** |
| L_A | 58.9 | **30.4** | **−28.6** |
| 1–5 k | 31.8 | 27.1 | −4.8 |
| 5–10 k | 58.2 | 25.6 | **−32.9** |
| 10–20 k | 59.1 | 26.4 | −32.5 |
| 20–50 k | 59.9 | 33.3 | −26.5 |
| 中位底噪 | 28.7 | 3.1 | −25.6 |
| 7.3 kHz | 54.1 | **8.6** | **−50.0** |
| 时域 RMS @1 m | 0.0338 Pa | 0.00186 Pa | 18× |

逐源面 OAP（含传播距离）也印证同一结论：壁面 0.139 → 0.0064（21.7×），叶轮 0.023 → 0.0022（10.8×）；
扣除 1/r 的距离因子（10.7 dB）后，壁面仍低约 16 dB、叶轮低约 10 dB。

值得注意的是 **1–5 kHz 只差 4.8 dB**：NCC 去掉的是界面噪声，物理的中低频部分基本保留。

### 16.8 NCC 整机 vs 风扇单独

| @1 m | of14（2 风扇 + 7 壁面，NCC） | poly_v4（1 风扇 + 机壳，多面体 AMI） | Δ |
|---|---:|---:|---:|
| OASPL | 31.2 | 28.7 | **+2.5** |
| L_A | 30.4 | 23.8 | +6.5 |
| 1–5 k | 27.1 | 12.5 | **+13.3** |
| 10–20 k | 26.4 | 27.8 | −1.5 |
| 20–50 k | 33.3 | 35.7 | −2.1 |
| 2.0 kHz | 22.1 | 0.6 | +21.5 |

两者麦位相同（r ≈ 0.596 m）。同一套判据下：

- **AMI 整机（all_m1）比风扇单独高 33.0 dB**；
- **NCC 整机（of14）只高 2.5 dB**。

“多 7 个壁面 + 1 个风扇”物理上就该高几个 dB，NCC 给出的 2.5 dB 是合理的量级；
AMI 版的 33 dB 则是界面噪声的贡献。

### 16.9 排序与结论

按同一几何族（fanonly）的 OASPL @1 m 与权重 std：

| 排名 | 界面方案 | 权重 std | 主阶 | 7.3–7.4 kHz | OASPL | L_A |
|---|---|---:|---:|---:|---:|---:|
| 1 | **NCC（OF-14）** | 无权重表 | — | 8.6 | 31.2 | 30.4 |
| 2 | 多面体 AMI（v4） | 0.47 % | 361（抖动） | 2.7 | 28.7 | 23.8 |
| 3 | 多面体 AMI（v3） | 7.08 % | 74 | 30.7 | 36.1 | 34.0 |
| 4 | quad AMI（steady） | 7.36 % | 73 | 38.5 | 45.7 | 42.6 |

结论可以写成一条因果链：

1. 界面权重误差是伪声的能量来源（第 12 节定性；本节定量到 std 与主阶）；
2. 把界面从 quad 换成多面体，误差降 15 倍，7.3 kHz 伪音降 36 dB；
3. 再换成 NCC（无权重表、交线新面守恒），伪音彻底消失，整机比风扇单独只高 2.5 dB。

### 16.10 注意事项

- of14 写作时为 2.5 转（2 ms RMS 已稳定在 0.0021 Pa，但高频统计仍粗）；2026-12-01 复核已到 0.0629 s（6.3 转），随后 MPI abort——projected volume fraction 最后 5 步 0.097→0.545（§17.8）；其余算例 4–10 转；
- 几何并不完全可比（1 风扇 + 机壳 vs 2 风扇 + 7 壁面；v2412 vs OF-14），
  绝对量只用于“量级是否合理”的判断，受控结论来自 16.4/16.5/16.7 三组；
- 所有 A 计权按 IEC 61672-1 解析式逐谱线施加（1 kHz 归零 + 2 dB），20 kHz 以上属外推；
- 图与脚本在 `openfoam_fanonly_steady_noise/hf_compare/`：
  `spl_steady_vs_polyv4.py`、`spl_poly_v3_vs_v4.py`、`spl_poly_v4_vs_all_m1.py`、
  `spl_allm1_vs_of14.py`、`spl_of14_vs_polyv4.py`、`aweight_family.py`、`poly_v4_Aweight.py`、
  `poly_v4_ami_spectrum.py`、`ami_target_quality.py`、`timedomain_allm1_vs_of14.py`。

---

## 17. 全案例复盘：libAcoustics 计算 SPL 的数值伪噪声与最有效方法（2026-12-01）

> 本节把 2026-11-16 → 11-29 的分散结论收敛成一份可执行的“治理方法”。
> 数据：`/home/ubuntu/shared` 下 46 个原始条目（约 30 个算例）的 `acousticData/*-time.dat`、`log.pimpleFoam` 的 AMI 权重、`diag_d1d2` 的壁面探针。
> 口径：统一 Hann 窗、PSD 积分、1 m 球面归一；伪音带取主阶 × 100 Hz ± 120 Hz（240 Hz）。与第 12–16 节使用不同窗口的数字会并列标注，**不要跨窗口直接比较**。

### 17.1 一句话结论

**最有效的办法不是在 libAcoustics 里滤波或调参，而是“换掉产生伪压的界面 + 用单闭面、远场 observer 正确提取”。**

libAcoustics 是后处理器：它把 `p` 里的伪压忠实地积分成远场声压，但**不能无中生有，也不能把已经进入 `p` 的伪压还原掉**。
伪声的因果链已被四组独立证据闭合：

```text
quad AMI 两侧面片不重合
  → 每步 Σw 偏离 1，误差是转角的纯几何函数
  → 单阶集中（73/rev，功率占 62%）的“旋转声源”
  → 壁面 p 出现 7.3 kHz 窄带（0.5 mm 探针 80–90 dB）
  → FWH 输出 7.3 kHz 伪音（@1 m 40–57 dB）
  → 换多面体界面：权重误差降 15 倍，伪音 −35 dB
  → 换 NCC：无权重表、交线新面守恒，伪音 −46 dB
```

### 17.2 按实测收益排序

| 排名 | 措施 | 实测收益 | 代价 | 证据 |
|---|---|---|---:|---|
| **1** | **NCC（OF-14）替换 quad `cyclicAMI`** | OASPL 61.6→33.0（**−28.6 dB**）；7.3 k 57.5→11.6（**−45.9 dB**）；10–20 k 底噪 26.5→−2.7 | 换分支、22 s/步、projected fraction 需监控 | all_m1 vs all_m1-of14，同窗口 0.0429–0.0629 s |
| **2** | **多面体/高质量界面 AMI**（权重 7.1%→0.47%） | 同几何 OASPL 45.5→28.7（**−16.8 dB**）；7.3 k 40.5→5.9（**−34.6 dB**）；5–10 k −21.3 dB | 重做界面网格，不改求解器 | steady vs poly_v4，同窗口 0.0387–0.0687 s |
| **3** | **libAcoustics 面法向用 `-Sf`** | 20–200 Hz 57.2→29.7（**−27.5 dB**）；OASPL 77.5→76.9 | 已合入，零成本 | all(旧) vs m1(新)，窗口 0.03–0.0529 s |
| **4** | **BDF2 → CD4/SG 微分** | 20–50 k **−9.4 dB**；OASPL −2.0 dB | 改库/后处理 | 白噪声增益仿真，§12.2.2 |
| **5** | **保守加权 + Hermite 沉积 + 抗混叠** | 20 k 精度 +1.1 dB；**不降噪**，单独用可能加重混叠 | 改库 | deposit 仿真，§12.2 |
| **6** | 低通 / notch（≤0.4 fs） | 40 k 以上 >20 dB；7.3 k 可 notch | 低通会误伤 6/8 k BPF；notch 需权重阶次证据（219 vs 220） | §13.6、§15.5 |

如果只能做一件事，按约束选：

| 约束 | 做这一件 | 预期 |
|---|---|---|
| 能改网格，不想换分支 | 把“过轴薄圆盘”界面改成**叶尖外 3–5 mm 的圆柱面 + 角向等分**，或复刻 poly_v4 的界面网格（覆盖 0.969、权重 std 0.47%） | 伪音 −33…−35 dB；5–10 k −21 dB |
| 能换分支 | **OF-14 + NCC + `correctMeshPhi`** | 伪音 −42…−50 dB；OASPL −29 dB |
| 只能改 libAcoustics | `-Sf` 法向 + CD4 微分 + 单闭面 + 1/2/4 m observer | 20–200 Hz −27 dB；20–50 k −9 dB；**7.3 k 不动** |
| 只能后处理 | 按权重阶次做 7.3 k/14.6 k ±50 Hz notch，并报告剔除量 | 总级 −0.9…−6.4 dB（取决于伪声占比） |

没有“只改一个求解器参数就降 20 dB”的选项；以上四行是按代价从高到低排列的**唯一有效路径**。

### 17.3 全案例盘点

| 组 | 算例 | 界面/设置 | 状态与结论 |
|---|---|---|---|
| laptop 整机 | `openfoam_fwh_m4_all` | quad AMI，旧法向 | 20–200 Hz 虚高；5 k 以上不变 |
| laptop 整机 | `openfoam_fwh_m4_all_m1` | quad AMI，`-Sf` | 主基准；OASPL 76.7、20–50 k 75.3 |
| laptop 整机 | `openfoam_fwh_m4_all_m2` | backward + 紧 p | 4 转窗口，20–50 k 78.2（+2.9 dB）；升阶未降噪 |
| laptop 整机 | `openfoam_fwh_m4_all_m3` | A3.1，dt 5e-6 | 1.75 转；20–50 k 87.3；7.3 k 仍 72.1 |
| laptop 整机 | `openfoam_fwh_m4_all_m4` | m1 重复 | OASPL 76.8 vs 76.7，各带 ±0.2 → 确定性 |
| laptop 整机 | `openfoam_fwh_m4_all_m5` | LES WALE，dt 2e-6 | 1.5 转；20–50 k 84.4，lag-1 −0.92；未改善 |
| laptop 整机 | `openfoam_fwh_m4_all_m6` | 渗透面 `FwhPermeable` | 40.7 vs 76.9（低 36 dB），未验证 |
| laptop 整机 | `openfoam_fwh_m4_all_m7` | `momentumPredictor no` | 与 m1 同级 |
| laptop 整机 | `openfoam_fwh_m4_all_m1-of14` | **OF-14 + NCC** | 可用到 0.0629 s（6.3 转）；OASPL 33.0；随后 abort |
| laptop 纯叶轮 | `openfoam_fwh_m4` / `_m1` | 旧/新库 | OASPL 57.7；84% 能量 >20 k；lag-1 −0.57 |
| fan-only | `openfoam_fanonly_steady_noise` | quad AMI，MRF | 10 转基准；主阶 73，伪音 40.5 |
| fan-only | `openfoam_fanonly_transient_noise` | v1 quad AMI | 主阶 51，5.1 k 伪音 40.4 |
| fan-only | `_poly_v2` / `_v3` | 多面体 AMI | 主阶 52/74；伪音 38.2/31.6 |
| fan-only | `_poly_v4` | 多面体，权重 0.47% | **5–20 k 伪音消失**；OASPL 28.7；84% 能量仍 >20 k |
| fan-only | `_of14` | NCC | 只写出 0 值后 abort，无可用数据 |
| fan-only | `_voxel` / `_voxel_v0` | 体素 8.88 M | 198 步 SIGFPE；AMI target 最小权重 2.5e-5→0 |
| 2 风扇 | `openfoam_transient_noise_poly_v0` | 多面体 | 第 3 步 SIGFPE（AMI 权重 0） |
| 热/流/声 | `openfoam_laptop_thermal_transient_noise_poly(_v0)` | CHT | 仅 1–2 个样本，未进入声学 |
| PCWE | `openfoam_fanonly_steady_noise_pcwe(_v0)` | pcweFoam | 长跑进行中；与 FWH 差 28.5 dB（shakeout） |
| 诊断 | `diag_d1d2` | 6 分面 FWH + 4 距离 + 8 探针 | **本轮 1/r、壁面 p、分面求和的核心证据** |
| 诊断 | `diag_perm` / `p0_ab` / `p0_smoke` | 渗透面 / P0 A/B | 只 2–100 步，未形成结论 |
| 性能/移植 | `n24` / `n24_mtest` / `n96_bindcore` / `nomotion` / `ofv2606` / `recon_m1` | 并行/重建 | 不作噪声结论 |

### 17.4 新增的可复算证据

#### 17.4.1 权重阶次与伪音频率 1:1

从 `log.pimpleFoam` 提取 `AMI: Patch source sum(weights) max`，对最后 2 转做阶次 FFT（100 Hz = 1 阶）：

| 算例 | min | max | std | 主阶（功率占比） | 240 Hz 伪音带 @1 m | 位置 |
|---|---:|---:|---:|---|---:|---|
| steady（quad） | 1.004 | 1.337 | 0.0900 | **73（61.7%）** | 40.5 | 7.3 k |
| transient v1（quad） | 1.001 | 2.033 | 0.0671 | 51（6.1%） | 40.4 | 5.1 k |
| poly v2 | 1.001 | 2.018 | 0.0845 | 52（16.0%） | 38.2 | 5.2 k |
| poly v3 | 1.000 | 1.718 | 0.1095 | **74（29.3%）** | 31.6 | 7.4 k |
| poly v4 | 1.000 | 1.020 | **0.0048** | 361（48.1%） | 5.9 | 36.1 k（无线） |
| all_m1 | 1.004 | 1.341 | 0.0895 | **73（61.5%）** | 57.5 | 7.3 k |
| all_m1-of14（NCC） | 无权重表 | — | — | — | 11.6 | 7.3 k |

三条判读：

1. 伪音频率严格等于“主阶 × 100 Hz”，不是 BPF（20 叶 → 2 kHz）；真实 BPF 族（2/4/6/8 k）在换界面后基本不变（±1 dB）。
2. **权重 std 不是唯一判据**：v3 的 std（10.95%）比 steady（9.00%）还大，但伪音低 8.9 dB，因为单阶集中度只有 29%，steady 是 62%。要同时看“单阶功率占比”和“幅值”。
3. v4 的改进来自**界面网格质量**（327 809 面、覆盖 0.969），不是“多面体”三个字本身：v3 也是多面体，权重误差仍 7%。

#### 17.4.2 壁面 p 里已经有这个音

`diag_d1d2` 在 7 个壁面 + 机壳内侧 0.5 mm 偏移处布置探针，同一流场、被动采样：

| 探针 | 位置 | 7.3 k 带 | 20–50 k 带 | lag-1 |
|---|---|---:|---:|---:|
| cover_top_tip1 | Cover 内壁 | 88.0 | 93.5 | 0.02 |
| case1 | 机壳 | 88.3 | 93.8 | 0.24 |
| case2 | 机壳 | 89.7 | 93.7 | 0.98 |
| fin1 | 散热片 | 85.6 | 90.9 | −0.01 |
| fin2 | 散热片 | 80.5 | 89.1 | −0.14 |
| near_mic | 与麦克风同点 | 27.3 | 34.4 | −0.23 |
| far_inside | 域内远点 | 24.6 | 33.9 | −0.37 |

壁面附近 7.3 k 达 80–90 dB，0.157 m 处只剩 27 dB——约 60 dB 的局部/水动力成分随距离迅速衰减。FWH 对闭合面的积分把大部分局部项相消；对**开口 patch** 则不会。
所以：伪音不是 libAcoustics “算出来的”，是 `p` 里就有的；但开口面/分面求和会把近场项当成声压，制造第二层伪声。

#### 17.4.3 1/r 检验：哪些 20–50 k 是声

`diag_d1d2` 同一流场，observer 0.157 / 0.5 / 1.0 m（2 m 未填满）：

| 对象 | 0.157 m | 0.5 m | 1.0 m | 0.157→0.5 衰减 | 判定 |
|---|---:|---:|---:|---:|---|
| FwhImp（两叶轮，闭凸体） | 65.3 | 56.3 | 47.6 | −9.0 dB（理论 −10.0） | 基本 1/r，是声 |
| FwhCover（单个开口壁面） | 72.7 | 67.9 | 59.3 | **−4.8 dB** | 不是 1/r，近场/水动力 |
| FwhCase（两个开口壁面） | 68.8 | **72.3** | 63.0 | **+3.5 dB** | 随距离升高，非传播 |
| FwhAll（叶轮 + 7 壁面求和） | 75.5 | 72.8 | 65.8 | −2.7 dB | 被近场项污染 |

窗口仅 0.004 s（401 点），绝对级有 ±1–2 dB 不确定度；**1/r 斜率**才是主判据。绝对 SPL 必须用单闭面 + 远场（≥1 m，最好 2 m）observer。

#### 17.4.4 法向修复的同窗口复核

| 量 | all（旧法向） | m1（`-Sf`） | Δ |
|---|---:|---:|---:|
| 20–200 Hz | 57.2 | **29.7** | **−27.5** |
| 200–1 k | 51.0 | 34.4 | −16.6 |
| 1–5 k | 51.9 | 47.9 | −4.0 |
| 5–10 k | 71.4 | 73.1 | +1.7 |
| 10–20 k | 76.2 | 74.5 | −1.7 |
| 20–50 k | 75.2 | 75.6 | +0.4 |
| OASPL 20–20 k | 77.5 | 76.9 | −0.6 |

窗口 0.03–0.0529 s；§0.3 的 −20.2 dB 来自更早的 0.014–0.0164 s 窗口，两者不矛盾。法向修复只解决低频/直流，**5 k 以上基本不变**；这与 §17.4.2 的“壁面压力本身是主项”一致。

#### 17.4.5 `useWallVelocity` 是 no-op（更正 §12.4 / p0_section）

`sampledPatch::sampleOnFaces()` 直接返回 `vField.boundaryField()[patchi][patchFacei]`（OpenFOAM-v2412 源码），固壁上就是 `movingWallVelocity` 的 `vS`，不是 cell 中心值。
因此 p0_section 里“取到 U_cell”的推断不成立；`useWallVelocity` 开关不改变结果，不要再在这条上花时间。
`cleanFreq` 也只是清理过期 retarded-time 数据的节拍（内存管理），不是滤波器。

### 17.5 五类伪噪声与判别

| 类型 | 频率特征 | 判别量 | 根因 | 最有效对策 |
|---|---|---|---|---|
| **A. 界面伪音** | 单根窄带，f = N×转频 | `Σw` 单阶占比 >10%，或 max Σw 超出 1±0.05；壁面 p 同频窄带 | quad AMI 非守恒 + 界面几何（过轴薄盘、切进叶尖间隙、角向不等分） | 换 NCC / 多面体界面 / 轴对称圆柱界面 |
| **B. 低频/直流伪声** | 20–200 Hz 偏高 | Σn·dS ≠ 0；wall 20–200 Hz 比叶轮高 20 dB | 法向启发式翻反（`-Sf` 未用） | `updateNormals()` 用 `-Sf` |
| **C. Nyquist/棋盘底噪** | 20–50 k 平台，lag-1 ≈ −0.6 | 叶轮面 lag-1、>20 k 能量占比 84% | 面采样/微分在 Nyquist 放大；未解析压力高频 | CD4/SG 微分、保守沉积、抗混叠、远场 |
| **D. 重复计数/开口面** | 总级偏高、1/r 不成立 | 各面之和 ≠ 单闭面；`FwhCover` 单独 77 dB | 壁面已闭合仍加内部叶轮面；只积一个开口 patch | 单闭面；分面只做诊断 |
| **E. 后处理/启动伪声** | 宽带、总级 90+ dB | 窗口含 t<0.005 s；未去均值/未加窗 | 启动瞬态、PSD 归一化、1/r 方向错 | 丢弃前 2–3 转；统一 Hann/PSD；检查归一化方向 |

### 17.6 四步流程与验收

**Step 0 — 判别（10 分钟）**

1. 5–10 k 是否有 >15 dB 台阶？20–50 k 是否平台？
2. 峰频 ÷ 转频是否为整数 N（73/51/52/74…）？是 ⇒ 界面伪音。
3. 日志 `Σw` 单阶占比 >10%，或 max Σw 超出 1±0.05 ⇒ 界面几何问题。
4. 壁面 0.5 mm 探针是否已有同频窄带？有 ⇒ 源在 p，不在 FWH。
5. 0.5/1/2 m 带级是否每翻倍 −6 dB？不是 ⇒ 近场/开口面。
6. 窗口是否含 t<0.005 s 启动段？含 ⇒ 先丢。

**Step 1 — 换界面（收益最大）**

1. NCC（OF-14，`createNonConformalCouples` + `correctMeshPhi`）：伪音 −42…−50 dB；代价是分支迁移、每步重新求交（22 s/步）。
2. 多面体/高质量界面 AMI：覆盖 ≥0.95、权重 std <1%、角向等分；本例 v4 0.47%，伪音 −33…−35 dB。
3. 界面几何（不换分支的最小行动）：把“过轴薄圆盘”改成“叶尖外 3–5 mm 圆柱面”，角向等分、轴对称。
4. **不要**先试 `matchTolerance` / `lowWeightCorrection` / `pcorr`：只能压 1–3 dB，或把阶次 52 换成 74，不会消除。

**Step 2 — 正确提取**

1. 壁面 7 个 patch 作为一个**单闭面**；叶轮在壁面内部时不要再加叶轮面；分面对象只做诊断。
2. sampledPatch 法向用 `-Sf`；STL/sampledSurface 仍走质心启发式，需单独验证 `Σn·dS = 0`。
3. observer 放 1 m 以上，最好 2 m + 4 m，用 2–3 个距离做 1/r 检验；不要从 0.174 m 外推。
4. 固壁 `U = vS`（库已正确）；可渗透面 `U = 流体速度`，确认 `vS = 0`。
5. 丢弃前 2–3 转；用最后 2–3 转，相邻窗口 OASPL 稳定在 ±1 dB。

**Step 3 — 压 FWH 放大**

1. BDF2 → 4 阶中心（后处理）或 Savitzky–Golay（在线）；20–50 k −9 dB，5 k 以下不变。
2. 线性 → 保守加权（按 Δτ 重叠长度）+ Hermite；先抗混叠，再升阶。单独换 Hermite 可能让 >20 k 更差。
3. 低通仅限 `fc ≤ 0.4 fs` 且 BPF 谐波 < `0.7 fc`；本例 7.3 k 在 8 k 带内，**不能**用 20 k 低通去“解决”7.3 k。
4. notch 只在权重阶次证据（单阶占比 >50%）下用；注意 73×3=219 与 20 叶第 11 次谐波 220 只差 100 Hz。

**Step 4 — 验收六条**

| # | 判据 | 通过线 |
|---|---|---|
| 1 | 权重单阶功率占比 | <10%（原 >60%） |
| 2 | 伪音带 @1 m | 本地底噪 +3 dB 以内 |
| 3 | 真实 BPF 族 2/4/6/8 k | 变化 ≤1 dB |
| 4 | 1/r（0.5/1/2 m） | 每翻倍 −6±1 dB |
| 5 | 相邻 2 转窗口 OASPL | ±1 dB |
| 6 | 壁面-叶轮相干 | 5–8 k 仍高（物理），>20 k 低（非相干底噪） |

### 17.7 无效/有害的做法

| 做法 | 实测 | 结论 |
|---|---|---|
| 减小 dt 到 5e-6 | 7.3 k 仍 72.1 dB | 无效；误差是几何量 |
| tolerance 1e-2→1e-3 | 阶次 52→74，伪音仍在 | 只换频率，不消除 |
| `lowWeightCorrection 0.3` | 低于阈值的面改用本单元值（零梯度），不是补权 | 不能修不匹配 |
| `pcorr`/`nOuter` 收紧 | 1–3 dB | 只能压低响应 |
| 只把 ddt 改 backward（m2，4 转） | 20–50 k 75.3→78.2（+2.9 dB） | 升阶≠降噪 |
| backward+limitedLinearV+dt 5e-6（m3，1.75 转） | 20–50 k 87.3；7.3 k 仍 72.1 | 更差（窗口也偏早） |
| LES WALE + dt 2e-6 | 20–50 k 84.4，lag-1 −0.92（1.5 转） | 未改善 |
| `cleanFreq` | 内存清理节拍 | 与滤波无关 |
| 全局 20 k 低通 | 会连 6/8 k BPF 谐波一起杀 | 7.3 k 在 8 k 带内，不可用 |
| 0.174 m 处 1/r 外推 | 20 k 时 D²/λ≈5 m | 不是远场 |
| 开口 patch 单独出总级 | Cover 20–50 k 不按 1/r | 近场/水动力 |
| 壁面 + 内部叶轮面求和 | FwhAll 比单闭面高 | 重复计数 |
| 含启动段统计 | 0.0023 s 时 93.9 dB | 虚高 40+ dB |
| 只跑 1–2 转 | 样本不足，OASPL 可差数 dB；m3/m5 的 20–50 k 反而更高 | 至少 4–8 转 |

### 17.8 未闭环与风险

1. **PCWE 交叉验证差 28.5 dB**：`pcwe_vs_fwh_check`（2026-11-30，shakeout）同一 observer/窗口 FWH 56.6 dB vs PCWE 85.0 dB（rms 0.0135 vs 0.357 Pa），PCWE 仅 354 样本；pcweFoam 长跑仍在进行。绝对级仍有系统性不确定度，相对比较不受影响。
2. **NCC 稳定性**：all_m1-of14 的 projected volume fraction 最后 5 步从 0.097 单调涨到 0.545 后 MPI abort；fan-only NCC 也 abort。收益真实，但当前 OF-14 实现需降 dt/界面滑移、监控 projected fraction。
3. **20–50 k 残余**：poly_v4 的 5–20 k 已干净，但 84% 能量仍在 >20 k，A 计权惩罚 −4.8 dB；不要把 28.7 dB 当“物理总级”。
4. **渗透面**：m6 的 `FwhPermeable` 比实体面低 36 dB，`diag_perm` 只写出 2 行；未验证前不要用。
5. **近场外推**：所有“@1 m”多是从 0.174–0.596 m 的麦克风做 1/r 外推；20 k 以上不成立，需真实 1/2/4 m observer。

### 17.9 复现与文件

- 全案例报告（含 46 个条目清单、四步流程、设置清单）：`/home/ubuntu/shared/SPL_numerical_noise_report.md`
- 四联证据图：`docs/figures/spl_noise_method_summary.png`
- 脚本：`/home/ubuntu/shared/spl_all_cases.py`、`headline_compare.py`、`ami_order_from_log.py`、`fanonly_family.py`、`old_new_normals.py`、`tone_band_240.py`、`plot_method_summary.py`
- 诊断数据：`/home/ubuntu/shared/diag_d1d2/`（6 分面 FWH + 4 距离 + 8 探针）
- 相关算例：`/home/ubuntu/shared/openfoam_fanonly_transient_noise_poly_v4`、`/home/ubuntu/shared/openfoam_fwh_m4_all_m1-of14`

![全案例证据](docs/figures/spl_noise_method_summary.png)

> 与前文的窗口差异：第 16.9 节的 of14 数字（OASPL 31.2、7.3 k 8.6）来自 3 转窗口；本节同窗口复算（0.0429–0.0629 s、240 Hz 带）为 33.0 / 11.6。两者不矛盾，**不要跨窗口直接比较**。

---

## 18. 在线耦合作业硬件利用率刷新（2026-12-08）

独立章节，采样于 2026-12-07 23:29–23:40（UTC+8）。不改写 §0–§17，也不并入 `docs/performance-fwh-2026-12-07.md`。全文见 [docs/performance-hw-2026-12-08.md](docs/performance-hw-2026-12-08.md)。

同一进程里有本库的两个 `FfowcsWilliamsHawkings` 对象。这次量的是整机，不是 FWH 块的秒数。

| # | 本次结论 |
|---|----------|
| 1 | 96 核约 99% user。8 个已占用核上的 triad 仍有 41.4 GB/s。求解器流量估算约 0.05–0.1 GB/s/rank |
| 2 | 最近 80 步平均 27.1 s；第 3700 步 108.7 s（libPCWE 的 `meshToMesh`，不是本库） |
| 3 | AMI 面集中在约 12 个 rank，最重 47114 面；网格编号同缓存行仅 15–19% |
| 4 | 默认 ISA 为 SSE2；大页关闭；rank 不绑核 |
| 5 | 本库积分循环不是这次的热点。FWH 的 0.3 s/步仍只记在 2026-12-07 那份文档里，本章没有重测 |

步时上的改动在 OpenFOAM AMI / GAMG 与 libPCWE `pcweCoupler`，条目和行号见该文 §4。

---
