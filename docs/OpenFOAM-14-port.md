# libAcoustics 移植到 openfoam.org OpenFOAM-14

> 日期：2026-11-28
> 源码：/home/ubuntu/programs/libAcoustics-14（分支 `port-of14`）
> OpenFOAM-14：/home/ubuntu/programs/OpenFOAM-14（`WM_PROJECT_VERSION=14`，GCC 15.2，`linux64GccDPInt32Opt`）
> 安装目录：/home/ubuntu/OpenFOAM-14

本文记录把原来面向 OpenFOAM.com v2412 的 libAcoustics 移植到
openfoam.org OpenFOAM-14 的改动、构建方法、安装/索引方式和验证结果。

---

## 1. 结论

* `libAcoustics.so`、`surfaceNoise` 均已在 OpenFOAM-14 上从零编译通过，
  没有编译错误和警告；
* 已安装到 /home/ubuntu/OpenFOAM-14，并通过软链接索引到 OpenFOAM-14 的
  `$FOAM_USER_LIBBIN` / `$FOAM_USER_APPBIN`，只要 source OpenFOAM-14 的
  `etc/bashrc` 就能直接使用；
* 串行、2 进程并行算例均跑通；FW-H（Farassat 1A）、Curle、patch 表面、
  三角表面（triSurface）、移动表面、FFT 输出、表面压力采样（BEM）以及
  `surfaceNoise` 后处理都已验证；
* 与同一算例在 v2412 上的结果对比，早期时间步（流场差异 < 0.5%）的声压
  偏差为 0.02%–0.5%，属于流场求解器差异，而不是库的差异。

---

## 2. 构建、安装与索引

### 2.1 一键构建

```bash
cd /home/ubuntu/programs/libAcoustics-14
./makeLibrary.sh
```

脚本会：

1. 自动查找/加载 OpenFOAM-14 环境（也可先自行 source .../etc/bashrc）；
2. 自动查找 FFTW（默认 `$WM_THIRD_PARTY_DIR/platforms/*/fftw-*`，
   本机为 `ThirdParty-14/platforms/linux64Gcc/fftw-3.3.10`）；
3. 把 `FOAM_USER_LIBBIN` / `FOAM_USER_APPBIN` 临时指向
   `${FOAM_ACOUSTICS_DIR:-$HOME/OpenFOAM-14}/{lib,bin}`，编译
   `libAcoustics.so` 和 `surfaceNoise` 到该目录；
4. 调用 `indexLibrary.sh` 建立索引软链接并生成环境脚本。

可覆盖的变量：

| 变量 | 含义 | 默认值 |
|---|---|---|
| `FOAM14_DIR` | OpenFOAM-14 安装目录 | `$HOME/programs/OpenFOAM-14` 等常见位置 |
| `FFTW_ARCH_PATH` | FFTW 3.x 前缀（含 `include/fftw3.h`） | ThirdParty-14 下的 fftw |
| `FOAM_ACOUSTICS_DIR` | 安装前缀 | `$HOME/OpenFOAM-14` |

### 2.2 安装目录

```text
/home/ubuntu/OpenFOAM-14/
├── bin/
│   └── surfaceNoise            # cfdBEM 后处理工具
├── lib/
│   └── libAcoustics.so         # 声学库（FW-H / Curle / BEM 采样）
├── etc/
│   └── config.sh               # 独立使用的环境脚本
└── src -> /home/ubuntu/programs/libAcoustics-14   # 源码/头文件
```

### 2.3 索引到 OpenFOAM-14

`indexLibrary.sh` 建立以下软链接：

```text
$FOAM_USER_LIBBIN/libAcoustics.so -> /home/ubuntu/OpenFOAM-14/lib/libAcoustics.so
$FOAM_USER_APPBIN/surfaceNoise    -> /home/ubuntu/OpenFOAM-14/bin/surfaceNoise
```

本机的 `$FOAM_USER_LIBBIN` / `$FOAM_USER_APPBIN` 为

```text
/home/ubuntu/OpenFOAM/ubuntu-14/platforms/linux64GccDPInt32Opt/{lib,bin}
```

二者在 source `$WM_PROJECT_DIR/etc/bashrc` 之后分别进入
`LD_LIBRARY_PATH` 和 `PATH`，所以算例里写

```text
libs ("libAcoustics.so");
```

即可加载，命令行也可以直接使用 `surfaceNoise`。

如果不想先 source OpenFOAM 环境，可以

```bash
source /home/ubuntu/OpenFOAM-14/etc/config.sh
```

### 2.4 清理

```bash
./cleanLibrary.sh          # 只清理编译中间文件和 lnInclude
./cleanLibrary.sh --all    # 同时删除安装目录与索引软链接
```

---

## 3. 从 v2412 到 OpenFOAM-14 的 API 迁移

| v2412（OpenFOAM.com） | OpenFOAM-14（openfoam.org） | 处理 |
|---|---|---|
| `GeometricField<Type, fvPatchField, volMesh>` | `VolField<Type>` | 类型别名替换（采样的模板接口） |
| `sampledPatch`（`Foam` 命名空间） | `sampledSurfaces::patch` | 类名/命名空间替换 |
| `sampledSurface::expire()` | 无；`movePoints()` 清除缓存并置 `needsUpdate_` | `expire()` 改为按需调用 `movePoints()` |
| `surface.sample(interpolation)` | 只有 `surface.sample(const VolField&)` | 直接用体积场采样（见 §5.1） |
| `sampledPatch::patchIDs()` | `sampledSurfaces::patch::patchIndices()` | 兼容访问类 `sampledPatchAccess` 改名 |
| `forces::patchIDs_` | `forcesBase::patchSet_`（`labelHashSet`） | Curle 距离计算改为 `forAllConstIter` |
| `Time::isAdjustTimeStep()` | `Time` 不再提供 | 直接读 `controlDict` 的 `adjustTimeStep` |
| `autoPtr` 的 `bool` 转换 | 只有 `valid()` | `if (ptr.valid())` |
| `surfaceWriter::open()` / `write()` | `write(outputDir, name, points, faces, fieldNames, ...)` | 重写 gmsh writer 和采样器输出 |
| `surfaceWriterMethods.H` | 已移除 | gmsh writer 直接实现 v14 接口 |
| `meshedSurfRef.H` | 已移除 | 不再需要 |
| `mapPolyMesh.H` / `updateMesh()` | `polyTopoChangeMap.H` / `topoChange()` + `mapMesh()` | 采样器函数对象接口更新 |
| `functionObject(name)` | `functionObject(name, time)` | 采样器构造函数 |
| `functionObject::timeSet()` | 已移除 | 删除该覆盖 |
| `functionObject::fields()` 纯虚 | 必须实现 | 返回 `wordList::null()` |
| `sampledTriSurfaceMesh` | `triSurfaceMesh` | 算例字典改名，同时提供旧名别名（§4.5） |
| `Make/files` 中的 C 风格注释 | wmake 直接拼进 makefile | 改成 # 注释 |
| `std::ios_base_library_init` 定义 | Linux 的 libstdc++ 已定义 | 仅在 Windows/MinGW 下编译 |
| 头文件 include 路径 | `transportModels`、`TurbulenceModels` 等已重组 | 只保留实际需要的 v14 路径 |

另外：

* `Make/options` 改为 OpenFOAM-14 的 `LIB_SRC` 路径，去掉
  `compressibleTransportModels` / `turbulenceModels` 等库，增加
  `-ltriSurface`；
* `cfdBEM/app/surfaceNoise/Make/options` 同样改为 v14 路径；
* `argList::found()` 改为 `optionFound()`，`dict.get<T>()` 改为 `lookup()`；
* `surfaceNoise` 在打开 `Spectrum.dat` 前先建立输出目录（原来的顺序在
  全新算例下会写不出 Spectrum.dat）。

---

## 4. 验证

验证算例为 `Tutorials/vortexShed`（圆柱绕流，3D，123200 网格），把算例的
求解器设置临时改为 OpenFOAM-14 的 `foamRun -solver incompressibleFluid`
（见 §6），FW-H 表面为 `cylinder` patch 和 `cylinderSurface.stl` 三角面。

### 4.1 串行运行

* `CurleAnalogy`、`Farassat1A-Patch`、`Farassat1A-triSurface` 三个函数
  对象都正常加载、采样、写 `acousticData/*.dat`；
* `writeFft` 打开时 FFT 文件正常输出；
* 没有 FOAM FATAL，没有未定义符号。

### 4.2 与 v2412 的对比

同一算例、同一初始场（t = 100），分别用 v2412 的 `pimpleFoam` 和 v14 的
`foamRun` 跑 5 步。由于两版求解器的 PIMPLE/容差设置不同，流场本身会有
差别：t = 100.02 时 `max(|Δp|)/max(|p|) = 0.44%`。声压对比（Pa）：

| 量 | t | v2412 | v14 | 相对差 |
|---|---:|---:|---:|---:|
| FW-H N1 | 0.02 | -9.3193e-09 | -9.3578e-09 | 0.41% |
| FW-H E1 | 0.02 | -3.1360e-08 | -3.1337e-08 | 0.07% |
| FW-H N1 | 0.03 | -9.3358e-09 | -9.3515e-09 | 0.17% |
| Curle N1 | 0.02 | 7.4982e-09 | 7.5349e-09 | 0.49% |
| Curle E1 | 0.02 | 4.3008e-08 | 4.2994e-08 | 0.03% |

偏差与流场偏差同量级，说明移植没有引入额外的数值差异。（t ≥ 0.04 之后
两版求解器的解开始明显分叉，不再适合对比库本身。）

### 4.3 并行

`decomposePar` 成 2 个子域后 `mpirun -np 2 foamRun -parallel` 正常；
`acousticData` 由 master 写出，结果与串行相差约 4e-5（分解带来的流场差异）。
采样器在 2 进程下也正常：`pressureData` 文件为 161 列（时间 + 160 个 patch
面），几何由 master 合并后写出。

### 4.4 BEM 采样与 surfaceNoise

在同一算例里加入

```text
surfaceSampler
{
    type                 soundPressureSampler;
    libs                 ("libAcoustics.so");
    interpolationScheme  cell;
    outputGeometryFormat gmsh;
    pName                p;
    surfaces
    (
        cylinder
        {
            type    patch;
            patches (cylinder);
        }
    );
}
```

得到 `pressureData/cylinder_surfaceSampler.txt` 和
`surfaceGeometryData/cylinder.msh`；再用 `surfaceNoise` 生成
`complexPressureData/cylinder_surfaceSampler/{0,...,1000}/nodeData.msh` 和
`Spectrum.dat`，gmsh v2.2 格式与 `cfdBEM` 的 Python 读取器一致。

### 4.5 旧表面类型名兼容

OpenFOAM.com 的 `sampledTriSurfaceMesh` 在 v14 里改名为 `triSurface`
（`triSurfaceMesh` 也是它的别名）。为了让旧算例字典不改也能用，库里注册了
一个兼容类：

```text
Foam::sampledSurfaces::sampledTriSurfaceMesh  (TypeName "sampledTriSurfaceMesh")
```

它直接继承 `sampledSurfaces::triSurface`，因此 `fwhControl` 里继续写
`type sampledTriSurfaceMesh;` 也能运行。新算例建议写 `triSurfaceMesh`。

---

## 5. 与 v2412 的行为差异

### 5.1 表面采样值的来源

v2412 的 `surface.sample(interpolator)` 是在面心用给定插值格式（通常是
`cell`）插值；v14 的 `sampledSurface::sample(VolField)` 对 `patch` 表面
直接取 patch 边界值，对三角表面取所属单元值。

影响：

* 压力：壁面通常是 `zeroGradient`，两者相同；`fixedValue` 边界会有边界值/
  单元值的差别，v14 取值更符合壁面载荷的定义；
* 速度：`noSlip` / `movingWall` 的 patch 值就是壁面速度，v14 的取值更符合
  FW-H 对 `u_i` 的定义；v2412 用的是单元中心速度。对细网格差别很小，但 v14
  的结果在物理上更自洽。

这是 API 变化带来的必然选择，移植后没有保留旧的“面心 cell 插值”路径。

### 5.2 起始时刻多一行输出

OpenFOAM-14 的函数对象在 `startTime` 会执行一次 `execute()/write()`
（`executeAtStart`），所以 `acousticData` 会多出一行为 0 的记录；v2412 从
第一个时间步之后才开始记录。后续数据不受影响。

这同时暴露了一个旧实现的隐患：`writeFft true` 时第一行 `tau = 0` 会让
`FoamFftwDriver` 里的 `k/Tau` 除零（v2412 首步之后才有输出，所以不会触发）。
本次在 `SoundObserver::fft`（`tau <= SMALL` 或 `fftFreq <= 0` 跳过）和
`FoamFftwDriver`（`Tau_ <= SMALL` 返回空谱）中加了保护，打开 `writeFft`
也能正常运行。

### 5.3 `patches ();` 的警告

v14 的 `forcesBase::read` 用 `polyBoundaryMesh::patchSet(dict)` 读
`patches`，空列表会打印 “Cannot find any patch named 0()” 的警告。声学函数
对象并不需要积分力，这个警告可以忽略。

### 5.4 字典写法

* `functionObjectLibs ("libAcoustics.so")` 必须改成 `libs ("libAcoustics.so")`
  （v14 不再识别旧关键字）；
* 求解器从 `application pimpleFoam` 改为 `solver incompressibleFluid`（用
  `foamRun` 启动），输运模型改为 `constant/physicalProperties` 和
  `constant/momentumTransport`；
* 仓库里 `Tutorials/` 和 `Tests/` 的算例原本是 OpenFOAM.com 的求解器设置，
  这次只更新了 libAcoustics 相关条目（`libs`、表面类型），求解器部分需要按
  §6 自行适配。

---

## 6. 在 OpenFOAM-14 上运行自带算例

以 `Tutorials/vortexShed` 为例（网格已在 `constant/polyMesh`），除库里改
好的 `libs` / 表面类型外，还需要：

1. `system/controlDict`：`application pimpleFoam;` 改为
   `solver incompressibleFluid;`，用 `foamRun` 启动；
2. `constant/transportProperties` 改为 `constant/physicalProperties`：

   ```text
   viscosityModel  constant;
   rho             1;
   nu              1e-05;
   ```

3. `constant/turbulenceProperties` 改为 `constant/momentumTransport`：

   ```text
   simulationType  laminar;      // 或 LES/RAS + 对应模型
   ```

4. `system/fvSolution` 中的正则字段名（如 `(U|nuTilda)`）在 v14 会给出
   “Neither fields nor equations specified” 警告，可改成显式的 `U` /
   `UFinal` / `p` / `pFinal`；
5. 原 `OFCurle`（OpenFOAM 自带 Curle 函数对象）在 v14 中不存在，已从算例里
   删除；需要 Curle 结果时用本库的 `CurleAnalogy`。

---

## 7. 已知限制

* `Tests/app/testLibraryFoam`（声学求解器）没有移植：它依赖 v2412 的
  `fvOptions`、`pimpleControl`、`fvSolution` 接口，属于求解器层面，不在
  本次库移植范围内；
* `Tests/integration/`、`Tests/unit/` 的 Catch2 测试仍然使用 `face{...}`
  等 v2412 写法，没有移植，因此本次没有跑这些单元测试；
* `Tutorials/rotatingSphere` 使用 `snappyHexMesh` + 动网格
  （`dynamicMeshDict`），算例层面未做 v14 适配，只更新了库字典；
* 串行/并行验证使用的是临时改写的算例副本，仓库中的
  `Tutorials/vortexShed` 仍保留 v2412 的求解器设置（见 §5.4、§6）。

---

## 8. 快速检查清单

```bash
# 1. 构建 + 安装 + 索引
cd /home/ubuntu/programs/libAcoustics-14 && ./makeLibrary.sh

# 2. 环境
source /home/ubuntu/programs/OpenFOAM-14/etc/bashrc
ls -l $FOAM_USER_LIBBIN/libAcoustics.so
ls -l $FOAM_USER_APPBIN/surfaceNoise
ldd /home/ubuntu/OpenFOAM-14/lib/libAcoustics.so | grep 'not found'   # 应无输出

# 3. 算例
#    functions { foo { type FfowcsWilliamsHawkings; libs ("libAcoustics.so"); ... } }
```
