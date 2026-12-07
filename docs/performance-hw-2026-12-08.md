# 在线耦合作业的硬件利用率刷新（2026-12-08）

> 独立章节。不改写、不并入 `docs/performance-fwh-2026-12-07.md` 与 `libAcoustics_analysis.md` §0–§17。
> 对象：`openfoam_laptop_thermal_transient_noise_poly_pcwe_dm2`
> 进程：`pimplePcweFoam -parallel`（libPCWE + 本库两个 `FfowcsWilliamsHawkings` 对象）
> 采样：2026-12-07 23:29–23:40（UTC+8），作业未中断
> 主机：2 × AMD EPYC 7R32，96 核，SMT 关闭，2 NUMA（距离 32），123 GB

本库与流动求解、PCWE 跑在同一批 rank 里。这一次量的是整机带宽、AMI 分布、网格编号和步时。FWH 块的墙钟本章没有重切，见文末。

`perf_event_paranoid=4` 且无 sudo，读不到内存控制器计数器。带宽来自绑核 triad（每元素 24 字节：读 a、读 b、写 c）。流量是按网格规模的估算。

---

## 0. 结论

| # | 结论 | 本次依据 |
|---|------|----------|
| 1 | 96 核约 99% user，内存控制器没有被喂满。8 个已占用核上的 triad 仍有 **41.4 GB/s** | 绑核 triad |
| 2 | 求解器流量估算约 0.05–0.1 GB/s/rank。忙在间接寻址的依赖链，不在 DRAM 带宽 | 网格规模估算 |
| 3 | 最近 80 步平均 **27.1 s**；第 3700 步 **108.7 s**（`mapInterval 50` 的 `meshToMesh`，不在本库） | `ExecutionTime` |
| 4 | 剩余约 10650 步、约 **80 h**（当时 `Time=0.126`） | 日志 |
| 5 | 每个 AMI 界面只落在约 12 个 rank，最重 47114 面 | 分解后的 `boundary` |
| 6 | owner/neighbour 同缓存行只有 15–19% | `owner`/`neighbour` |
| 7 | 库与 OpenFOAM 按 `-O3` 编译，默认 ISA 为 SSE2 | `gcc -dM`、`c++Opt` |
| 8 | 大页关闭，页表约 960 MB；rank 不绑核，数秒内就迁移 | `/proc`、node meminfo |

本库的在线 FWH 不是这次采样所指出的热点。热点在 OpenFOAM 的 AMI 重建、`correctPhi`/GAMG，以及 libPCWE 的 `meshToMesh`。那些改动的记录在 libPCWE `docs/performance-2026-12-08.md`，本章把同一组实测留在本仓库，避免只留一个跨仓库链接。

---

## 1. 作业

| 项 | 值 |
|---|---|
| 启动 | `mpirun -np 48 --bind-to none pimplePcweFoam -parallel` |
| 同机 | `..._poly_pcwe_dt2` 另 48 rank，同样不绑核 |
| 负载 | load ≈ 99.6；1 秒采样 98% user、2% sys、0 idle |
| 交换区 | 8 GB 已满，采样时无换入换出 |
| Δt | 6.9444445e-6 s；风扇 `omega` 628.32 rad/s，每步 0.25° |
| 进度 | `Time=0.12601389`，约 3746 / 14400 步 |
| 连续性 | `pcorr` 后 `sum local ≈ 1.5e-9`，累计 `3.14e-6` |
| Courant | 平均 `1.97e-4`，最大约 16.5 |

日志每步仍是：两次 AMI 重建（397619 与 398156 面）、`pcorr` 4 次 GAMG、动量各 2 次 Gauss-Seidel、压力 1+4 次 GAMG。50 s 的日志跟踪只收到 23 行，没有覆盖完整一步，所以没有新的阶段秒数。

---

## 2. 带宽、编号、页

### 2.1 triad

线程钉在指定核上，用线程 CPU 时间计时。SMT 关闭，这些核与求解器 rank 分时。

| 钉核 | 每核 | 合计 |
|---|---:|---:|
| 核 10 × 1 | 3.67 GB/s | 3.67 GB/s |
| 核 70 × 1 | 3.99 GB/s | 3.99 GB/s |
| 核 64–71 × 8 | 5.18 GB/s | **41.4 GB/s** |

双路 8 通道 DDR4-3200 名义约 410 GB/s；本机 123 GB，实际通道可能更少。满载下仍能测到 41 GB/s，控制器有余量。

估算：每 rank 约 85 万内部面，每步约 9 次压力 V 循环，细层大约 1–2 GB。27 s 内约 **0.05–0.1 GB/s/rank**。

### 2.2 内部面编号

| rank | 内部面 | 同一 64 B 行 | 平均 `\|owner−neighbour\|` | `\|d\|>1024` |
|---:|---:|---:|---:|---:|
| 0 | 850912 | 15.3% | 2441 | 8.4% |
| 30 | 828659 | 18.1% | 1994 | 7.8% |
| 47 | 810030 | 19.1% | 2568 | 8.2% |

这决定 Gauss-Seidel / DIC 对 `bPrime` 的间接读-改-写是否打在 L2 上，也决定本库若在同一 rank 上做逐面历史或面速度差分时的缓存行为。当前编号下，细层工作集大于 512 KB L2。

### 2.3 页与迁移

| 项 | 值 |
|---|---|
| THP | `madvise`，两个节点 `AnonHugePages=0` |
| 页表 | node0 364 MB + node1 597 MB |
| 单 rank | RSS 约 750 MB；node0 620 MB + node1 117 MB；允许核 0–95 |
| 8 s | 本算例抽样 rank CPU 86–98%，6 个里 5 个换核，非自愿切换 35–101 次/秒 |
| wchan | 480 次采样全是 0（用户态，含忙等） |

`tools/hwprobe/membw.c`（在 libPCWE）的 `c0` 不参与 `pthread_setaffinity`，打印的核号不可信。上表是另写的绑核探针。

### 2.4 ISA

系统 GCC 默认只有 SSE2。OpenFOAM `c++OPT=-O3`，无 `-march`。本库若与那套规则一起编译，Farassat 里能向量化的标量循环也停在 SSE2。间接寻址的面循环本身受益有限。

---

## 3. AMI 面落在少数 rank

| patch | 总面 | 有面的 rank | 最大 | 相对 48 rank 平均 |
|---|---:|---:|---:|---:|
| ami_rotation1_air_domain | 397619 | 12 | 37351 | 4.5× |
| ami_air_domain_rotation1 | 397619 | 12 | 45671 | 5.5× |
| ami_rotation2_air_domain | 398156 | 12 | 35349 | 4.3× |
| ami_air_domain_rotation2 | 398156 | 11 | 47114 | 5.7× |

没有 rank 同时拥有两个风扇的 AMI 面。`decomposeParDict` 只有 `method scotch`。界面集合操作由最重 rank 决定，其余 rank 在该阶段空转或忙等。这不是本库的循环，但 FWH 与它共用同一批 rank 和同一次 `MPI` 同步。

---

## 4. 与步时有关、但不在本库里的代码

记在这里，是因为它们决定本库每次采样之间要等多少墙钟。改动位置在 OpenFOAM-v2412 与 libPCWE，不在本仓库。

1. **AMI 每步全量重建。** `cyclicAMIPolyPatch::initMovePoints` 约 537–540 行无条件 `upToDate(false)`。每步只转 0.25°，权重和已经在约 0.97–1.03。可加 `amiRebuildInterval`（例如 4），或改成 `(θ, z)` 分箱裁剪，并把同一角向扇区两侧分到同一 rank。
2. **`correctPhi` 每步 4 次 GAMG。** `pimplePcweFoam.C` 约 123–134 行。`pcorr` 只收到约 0.1。可每 4–10 步一次，或 `maxIter 1`。
3. **`DICGaussSeidel` 双扫描。** `DICGaussSeidelSmoother.C` 约 90–91 行；依赖链在 `GaussSeidelSmoother.C` 约 166–169 行。先 `CuthillMcKee` 重编号，光滑器改为 `DIC`，`nCellsInCoarsestLevel` 提到 2000–8000。
4. **`meshToMesh` 的 `imCellVolumeWeight`。** libPCWE `pcweCoupler.C` 约 185–201 行。第 3700 步的 108.7 s 来自这里。光滑声源可改 `imCellPoint`。
5. **声学子循环。** 流动 Δt 受 6 mm 声学 CFL 限制，而流动 Courant 平均只有 `2e-4`。子循环 2 次则流动侧步数减半。最大 Courant 会到约 30，那些单元已经欠解析。
6. **`-march=znver2` 与 `MADV_HUGEPAGE`。** 见 §2.3、§2.4。
7. **每作业 24 rank、按 socket 绑定。** 同日较早标定约 15 s/步，本章没有复测。

预期（外推，未做 A/B）：现状约 80 h；绑核后约 45 h；再加压力/`pcorr` 约 30 h；再加 AMI 治理约 20 h；流动步长再翻倍约 10 h。验收看 continuity error、AMI 权重和，以及传声器与 FWH 的 1/3 倍频程（目标频段约 2 dB 内）。

---

## 5. 对本库

本次没有重测 FWH 块的秒数。50 s 窗口没有盖住从 `ExecutionTime` 到下一次 Courant 打印的完整间隙。因此 2026-12-07 那份 FWH 文档里的 0.3 s/步、1.1% **不在本章更新**，也不在这里改写。

这一次能确定的只有：

- 步时仍是约 27 s，外加每 50 步一次约 109 s 的映射重建；FWH 若仍是零点几秒，占比不会变成热点。
- 两个对象仍每步采样（`probeFrequency 1`）。在 rank 每秒迁移数十次、内存跨 NUMA、4 KB 页的前提下，本库的逐面读取会跟流动场一起错过 L2/L3。绑核、大页、`CuthillMcKee` 会改善本库，但收益上限就是 FWH 自己那一小段，不是那 27 s。
- 本库没有需要为这次瓶颈去改的积分循环。优先项是 §4，不在 `FfowcsWilliamsHawkings`。

若以后要单测本库：在绑核之后，用日志里 `writing force and moment files` 到下一次流动打印的间隙重切墙钟，并与 2026-12-07 的 0.3 s 对照。本章不预填这个数。
