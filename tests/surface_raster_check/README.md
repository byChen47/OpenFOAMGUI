# surface_raster_check — 软件三角形光栅器 OFSurfaceRaster 验证

独立验证 `src/ofsurfaceraster.h` / `src/ofsurfaceraster.cpp`（`OFSurfaceRaster`）：
一个只依赖 QtGui/QtCore + C++17、无 Widgets / OpenGL 依赖的软件三角形光栅器，
供 Mesh Scene 的 **Point Data 平滑着色**（逐顶点颜色插值、类似 ParaView 的连续场显示）
以及 Slice / Clip 多边形渲染使用。它把三角形的屏幕坐标、深度和顶点颜色逐像素
光栅化到一张**透明背景、预乘 alpha** 的 `QImage`（`Format_ARGB32_Premultiplied`）中，
带 z-buffer、逐三角形 alpha、可选 2x 超采样，并在 `image()` 时做一次缓存。

本目录不参与主程序构建，`OpenFOAMGUI.pro` / docs / `wbmeshscene.*` 均未改动。
目录中只保留源码、生成的 PNG、`selftest.log` 与本说明；构建产物全部放在 `%TEMP%` 并已清理。

## 文件

| 文件 | 说明 |
| --- | --- |
| `surface_raster_check.pro` | qmake 工程：`QT += core gui`、C++17、console；编译 `main.cpp` + `../../src/ofsurfaceraster.cpp` |
| `main.cpp` | 自测驱动：A–I 共 9 组用例、236 条断言、20 张 PNG、40k 三角形基准、一个逐像素暴力参考光栅器用于差分测试 |
| `images/` | 生成的 PNG（原始透明图 + 棋盘格合成预览 + 放大对比图），可保留用于人工检查 |
| `selftest.log` | 最后一次完整运行的 stdout（`236 checks, 0 failure(s)`，release / Qt 6.10.3） |
| `README.md` | 本文件 |

## 构建与运行（Qt 6.10.3 MinGW，Windows）

```powershell
$env:PATH='D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;'+$env:PATH
$build = Join-Path $env:TEMP 'ofsr_build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
Set-Location $build
qmake 'D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\surface_raster_check\surface_raster_check.pro' CONFIG+=release
mingw32-make -f Makefile.Release -j8

$env:QT_QPA_PLATFORM='offscreen'
& "$build\release\surface_raster_check.exe"            # 约 15 s，退出码 0 = 全部通过
# 可选：--out DIR 把 PNG 写到别处；--quick 跳过 80..128 px 大三角形的参考计时
& "$build\release\surface_raster_check.exe" --out (Join-Path $env:TEMP 'ofsr_images') --quick
```

- 程序是 console 应用，用 `QGuiApplication` + offscreen 平台插件；`main()` 在环境变量
  未设置时自动 `qputenv("QT_QPA_PLATFORM", "offscreen")`，不会弹窗。可以只用
  `QT_QPA_PLATFORM=offscreen` 运行，不需要字体。
- 默认把 PNG 写到本目录的 `images/`（编译期宏 `OFSR_TEST_IMAGE_DIR`）。
- 退出码：`0` 所有断言通过；`1` 有失败（打印 `[FAIL] line N: ...`）。
- 清理：`Remove-Item -Recurse -Force (Join-Path $env:TEMP 'ofsr_build')`；`images/` 与
  `selftest.log` 是保留的验证产物，若想重新生成直接重跑即可（会覆盖同名文件）。

## 最终 API（与 lead 约定一致）

```cpp
struct OFRasterVertex {
    float x = 0.0f;   // 输出像素坐标（图像左上角为原点，x 向右、y 向下）
    float y = 0.0f;
    float z = 0.0f;   // 深度：越大越靠近观察者（与 WbMeshScene 的 cam.z 约定相同）
    float r = 0.0f;   // 0..255 sRGB 字节值，屏幕空间线性插值（Gouraud）
    float g = 0.0f;
    float b = 0.0f;
};

class OFSurfaceRaster {
public:
    explicit OFSurfaceRaster(int width, int height, int supersample = 1); // 1 或 2（钳制）
    void clear();                                   // 全透明，z = -inf；计数/缓存复位
    bool isEmpty() const;                           // 自构造/上次 clear 后没有画出任何像素
    void addTriangle(const OFRasterVertex &a, const OFRasterVertex &b,
                     const OFRasterVertex &c, float alpha = 1.0f); // alpha 0..1，默认不透明
    int triangleCount() const;                      // 已接受（非退化、非全屏外）的三角形数
    QImage image() const;                           // 输出尺寸、ARGB32_Premultiplied、透明底
    int outputWidth() const;                        // 实际输出尺寸（见下方限制）
    int outputHeight() const;
};
```

### 行为约定

- **采样**：输出像素中心采样（像素 `(i,j)` 的中心为 `(i+0.5, j+0.5)`）。覆盖判定 =
  边界函数 + 重心坐标 + **top-left 填充规则**（在边上且属于 top/left 的像素中心归该三角形）。
  相邻三角形共享边时边界像素**只被覆盖一次**：无裂缝、无重复混合（前提是共享顶点坐标
  位级一致）。1x 不透明三角形的 alpha 只有 0 / 255 两种。
- **深度**：以 float 与 z-buffer 比较，**严格 `>`** 才写入；相等保留先画的。z-buffer 清为
  `-inf`。`alpha < 1` 时若通过深度测试，混合颜色**并写入该 z**（包括 `alpha == 0`：不写
  颜色但占据深度，这是按 lead 规格实现的；见 D 组用例与"已知限制"）。
- **颜色**：r/g/b 输入先钳制到 0..255，按屏幕空间线性（Gouraud）插值，**不做 gamma 校正**，
  输出时四舍五入到字节；不透明写 `0xFFRRGGBB`。
- **alpha**：逐三角形，`clamp(0,1)`；NaN → 0；`>=1` 走不透明快速路径；`0<alpha<1` 在预乘
  ARGB32 上做 source-over：`out = src*alpha + dst*(1-alpha)`（含 alpha 通道），四舍五入。
- **忽略的输入**：任一分量非有限（NaN/±Inf）的三角形、零/近零面积（2·面积 ≤ 1e-12 内部
  像素²）、退化/共线/重点三角形、包围盒不覆盖任何像素中心的三角形（含完全在画面外）。
  这些不会崩溃、不改变图像、不计入 `triangleCount()`。
- **越界坐标**：包围盒先夹到图像范围再循环；±1e30 / ±1e38 级别的顶点经测试可安全处理
  （见 E 组）。`x`、`y` 可以是输出像素坐标下的任意浮点值。
- **2x 超采样**：`supersample >= 2` 时内部按 2× 尺寸（3840×2160）光栅化，`image()` 用自写
  的 2×2 盒式滤波（对预乘通道求平均、四舍五入）降采样；输出坐标仍是输出像素。`image()`
  结果缓存，重复调用不重复降采样；`clear()` / `addTriangle()` 使缓存失效。返回的 `QImage`
  是隐式共享副本：之后再画三角形不会改变之前拿到的图（1x 写入时 Qt 自动 detach；2x 是新
  分配的降采样结果）。
- **`triangleCount()`**：自构造/上次 `clear()` 起，通过校验、且包围盒内存在画面内像素中心
  的三角形数。被深度测试全部拒绝的三角形仍计数；包围盒与画面相交但实际不盖住任何像素中心
  的三角形也计数（只保证"完全在画面外/退化/非有限"不计数）。
- **`isEmpty()`**：自构造/上次 `clear()` 起没有像素通过深度测试并产生颜色（`alpha > 0`）。
  仅提交过 `alpha == 0` 三角形或全部被拒绝时为 `true`。
- **尺寸限制**：宽高各自夹到 `[1, 16384]`；若输出像素数 > 32 Mi 则按比例缩小两边；
  若内部采样数（`w*h*ss²`）> 64 Mi 则自动把 2x 降为 1x（例如 ≥8K 输出用 2x）。
  正常桌面分辨率（≤ 4K）不受影响。分配失败时退化为 1×1 透明图，所有调用仍安全。

## 实现要点

- **边函数**：校验后把顶点按 `area2 = (v1-v0)×(v2-v0) > 0` 归一化，定义三条边函数
  `e0: v1→v2`、`e1: v2→v0`、`e2: v0→v1`，内部权重 `w_i = e_i / area2`。顶边/左边判定为
  `dy < 0 || (dy == 0 && dx < 0)`，反向遍历同一条边不可能同时满足 ⇒ 边界像素唯一归属。
- **扫描线**：每行先用边函数根 `floor(t)` / `ceil(t)` 求保守区间，再用精确 top-left 规则
  从两端裁剪（`covered()`）。因为三个边函数对 x 都是线性的，每行被覆盖的像素必为连续区间，
  裁剪后内层循环**不需要任何边判定**，只做 z 比较 + 属性递增。
- **属性插值**：`attr = attr0 + (attr1-attr0)*w1 + (attr2-attr0)*w2`，在行首像素精确求值，
  之后每像素 4 次加法递增（alpha=0 路径只有 z 递增）。常量 z 的三角形 z 精确等于顶点值，
  因此等深严格 `>` 的"先画者保留"是逐位精确的。
- **不透明路径的 SSE2 加速**：x86/x86_64 上 4 像素一组（`_mm_cmpgt_ps` + 掩码选择 + float
  颜色钳制/取整/打包），一组内没有任何通道通过时用一次分支跳过；每行尾部 0..3 像素走标量
  路径。非 x86 平台自动退回纯标量（`OFSR_HAVE_SSE2=0`）。alpha 混合与 alpha=0 始终标量。
  不透明内点用 **float** 插值 z（z-buffer 精度），标量尾部和混合/alpha=0 用 double 插值后
  转 float；颜色取整规则与 `toByte()` 一致（`trunc(clamp(c+0.5, 0, 255.5))`）。
- **不分配**：颜色 `QImage`（内部尺寸）与 `QVector<float>` z-buffer 在构造时分配一次；
  `addTriangle` 不分配内存（`m_cache` 仅在失效时被释放引用，`image()` 时才分配）。
  1920×1080 1x：颜色 8.3 MB + 深度 8.3 MB；2x：33.2 + 33.2 MB，另加输出 8.3 MB。
- **单线程**：无锁、无静态可变状态；同一实例不可重入、不可跨线程同时使用（按约定）。

## 自测覆盖（236 条断言，全部通过）

| 组 | 内容 | 关键断言 / 观测 |
| --- | --- | --- |
| A1 渐变 | 600×450，大三角形顶点红/绿/蓝（z 相同） | 质心 `(300,160)` 原始值 `(85,85,85)`，与独立重心公式 `(84.6,85.1,85.4)` 差 ≤1；8 个内部采样点色差 ≤2；四角与三角形外透明；y=100 行覆盖 x=84..515，相邻像素通道差 ≤1、红色范围 0..212（平滑渐变）；1x 无半透明像素；覆盖 93,600 px，与解析面积一致 |
| A2 渐变四边形 | 480×240，2x，正方形沿对角线拆成两个三角形，颜色只随 x 从红到蓝 | 内部 420×180=75,600 像素**全部 alpha=255**（对角线无裂缝）；每像素与解析水平渐变误差 ≤2（最大 0.63）；图外透明。共享对角线在 2x 下有采样点正好落在边上 |
| B 遮挡 | 320×240：蓝色远三角形 z=0.2，红色近三角形 z=0.8 | 重叠区红色；仅远处蓝色；仅近处红色；背景透明。先远后近 |
| C 反序 / 等深 | 先近后远；两三角形同为 z=0.5；同几何同 z 换色 | 反序结果与前向逐像素一致（重叠仍红，仅远处蓝）；等深时先画的绿色保留、第二个三角形只填自己独占区；同几何同 z 第二次提交完全无效；等深"相等保留先画"成立 |
| D alpha | 红 0.5 叠在蓝不透明上 → 预乘 `(a=255,r=128,g=0,b=128)`；叠在透明上 → `(128,128,0,0)`；绿 0.5 叠蓝 → `(255,0,128,128)`；绿 0.5 叠红 0.5 叠透明 → `(192,64,128,0)`；两次红 0.5 → 预乘 192；alpha=0.5 的 z=0.8 之后提交 z=0.3 远三角形被拒；被深度拒绝的 alpha 混合不改色不改深度；alpha=1.0 与 2.5 不透明；alpha=-3 无色；**alpha=0 占深度**；共享对角线 alpha=0.5 的正方形（1x 与 2x）：内部 200×200 每像素**恰好混合一次**（a=128，无 64 裂缝、无 192 双画），外部 a=0 |
| E 健壮性 | NaN/Inf（x/y/z/r/g/b）、共线、重复顶点、近零面积、完全在画面外、1e20 之外、近 FLT 范围外、亚像素小三角形 | 16 个非法/画外三角形全部被忽略、不计数、图像保持全透明且不崩溃；±1e30 的覆盖全屏三角形：每像素不透明、中心颜色 `(64,64,128)` 与重心解析值差 ≤3；±1e9 的跨屏超薄三角形恰好覆盖 y=50 一行 200 个不透明像素、颜色 `(64,64,128)` 与解析值差 ≤3；±1e30/±1e9 极端细条不崩溃；alpha=NaN → 0 且占深度；非法输入后普通三角形仍正确；构造器负数尺寸钳到 1×1 且可绘制；`supersample=0` 等价 1x、`99` 钳到 2x（与 `2` 输出逐字节相同，2x 出现半透明边） |
| F 2x | 200×200 直角三角形（顶点 40.3,40.6 / 160.2,40.6 / 40.3,150.2），白 | 1x：alpha 只有 0/255，覆盖 6,555.0 px²（解析 6,570.5，误差 −15.5）；2x：半透明像素 344 个、alpha 值 {64,128,191} 三种、覆盖 6,561.5 px²（误差 −9.1，更接近解析面积）；缓存：重复 `image()` 返回同一缓冲（`constBits()` 相同），新增三角形后重算，旧快照不变（1x、2x 都测）；边缘 6× 放大对比图 |
| G 平滑场 | 640×360，80×45 网格 = 7,200 个三角形，顶点颜色为蓝→青→黄连续函数，z 为平滑曲面；1x 与 2x | 7,200 个三角形全部接受；**每个像素 alpha=255**（整幅 230,400 像素无任何裂缝）；400 个随机像素中心与解析分片线性场最大色差 0.50 (1x) / 0.89 (2x)，无超差；水平相邻像素最大通道差 3（视觉连续）；输出 `field_1x.png` / `field_2x.png` / 并排图 |
| H 重用 | 1x、2x 各做 24 轮 `clear()` → 交替画两个互补三角形（颜色随轮变化）→ 取图两次 | 每轮计数=1、内部像素颜色精确等于当轮颜色、互补区域全透明（无上一轮残留）、缓存稳定；`clear()` 把 depth 复位（先画 z=100，clear 后 z=−100 可见）；1x 快照在光栅器继续绘制后保持红色，新图显示更近的绿色；被深度拒绝的三角形不改变缓存内容 |
| I 差分 | 优化路径（扫描线裁剪 + top-left 修剪 + SSE2 块）对比测试内置的"逐像素扫全包围盒"暴力参考实现；96×72、80 个随机三角形（含越界坐标、越界颜色 −20..280、常量 z 取 {0,.25,.5,.75,1,−.5} 以制造大量等深、4 个退化三角形、混合 alpha {1,.5,.25,.75,0,1.5,−.5}）；1x/2x × 不透明/混合 | 4 种组合：接受三角形数一致；**alpha 逐像素完全一致**（0 失配）；预乘 RGB 最大差 1（不透明，float/double 取整）或 0（混合），阈值 2，0 失配 |
| PERF | 见下 | target 断言：mesh-40k、random-40k 的 ss=1 `addTriangle` 总耗时 < 150 ms |

`selftest.log` 里 `I. 差分` 的输出（`alpha mismatches=0`、`worst channel diff=1`）是优化正确性的主要证据；
`D` 的共享对角线测试是 top-left 规则"无裂缝、无重复混合"的主要证据。

## PNG 清单（`images/`，20 张）

原始图保留 alpha 通道；带 `_preview` 或 `_cases` 的图是把原始图合成到浅色棋盘格上的**仅用于查看**
的预览（光栅器本身不生成预览）。`_raw` 为白/透明以外的像素级证据。

| 文件 | 内容 | 查看要点 |
| --- | --- | --- |
| `gradient.png` / `gradient_preview.png` | A1 红绿蓝大三角形（透明底） | 颜色连续平滑；四角透明（预览中透出棋盘格） |
| `gradient_quad_2x.png` / `gradient_quad_preview.png` | A2 2x 红→蓝水平渐变正方形（两三角形共享对角线） | 无接缝、无裂缝；边缘外透明 |
| `occlusion_forward.png`、`occlusion_reverse.png`、`occlusion_tie.png` | B/C 原始图 | 都应是蓝底区 + 红/黄近三角形的正确遮挡 |
| `occlusion_cases.png` | 三图并排预览（先远后近 \| 先近后远 \| 等深先画者胜） | 左、中两幅相同（近者红）；右幅重叠处为绿色（先画），黄色只占新鲜区域 |
| `alpha_over_opaque.png` | D 面板 A 原始图 | 半透明红叠蓝处为不透明的紫（a=255）；叠透明处为半透明红 |
| `alpha_cases.png` | D 三个面板预览：0.5 叠色 \| 混合三角形占深度 \| 多层叠加 | 中图顶部红三角形只在绿色没占深度的地方出现；右图三层叠加 |
| `quad_alpha_2x_raw.png` / `quad_alpha_2x.png` | 共享对角线正方形、alpha=0.5 白、2x（原始 / 棋盘格预览） | 内部每像素恰好半透明一次；如有裂缝会出现更浅的格子，双画会出现更深的格子（实际 0 处） |
| `edge_1x.png` / `edge_2x.png` | F 直角三角形（白，透明底） | 2x 边缘像素带部分透明度 |
| `edge_zoom_1x_vs_2x.png` | 斜边中段 48×48 区域合成棋盘格后 6× 最近邻放大：左 1x，右 2x | 左：硬台阶；右：中间色调的过渡像素（抗锯齿） |
| `field_1x.png`、`field_2x.png`、`field_1x_vs_2x.png` | G 平滑场演示（Point Data 用例） | 连续渐变、无网格接缝/裂缝；1x 与 2x 并排 |
| `huge_coords.png` / `huge_coords_preview.png` | E ±1e30 覆盖全屏三角形的结果 | 整幅不透明、中心 `(64,64,128)`，边缘无破损 |

## 性能结果（`selftest.log`，1920×1080，release，`-O2`，i7-10870H 共享机器）

环境：Qt 6.10.3 MinGW 64、g++ 13.1.0、qmake `CONFIG+=release`（`-O2`）、`supersample` 1 与 2。
计时只含 `addTriangle` 循环（`clear()`、`image()` 分开计时）；1x 取 8/10 次最好成绩，2x 取 2 次最好成绩。
**本机当前被多个进程共享，单次测量波动可达 ±30–40%**；下表是 `selftest.log` 那一次的值，括号内是同日多次运行中观察到的最好值。

| 工作负载（40,000 个三角形） | 平均面积 / 过绘制 | 1x addTriangle | 2x addTriangle | 2x / 1x | 2x `image()` 降采样 | 1x `clear()` |
| --- | --- | --- | --- | --- | --- | --- |
| `mesh-40k`：200×100 网格铺满 1080p | ~52 px²，1.0× | **24.70 ms**（最好 22.6） | **53.85 ms**（最好 50.1） | 2.18× | 14.50 ms | 3.73 ms |
| `random-40k`：随机小三角形，直角边 8..18 px，随机位置/z/顶点色 | ~85 px²，~1.6× | **80.58 ms**（最好 80.6） | **210.05 ms**（最好 210.0） | 2.61× | 13.24 ms | 3.36 ms |
| `stress-40k`（重负载参考）：直角边 32..64 px，随机 z | ~1,152 px²，~22× | **308.00 ms**（最好 243.3） | **821.33 ms**（最好 748） | 2.67× | 13.46 ms | 3.87 ms |
| `large-40k`（参考，`--quick` 跳过）：直角边 80..128 px | ~5,408 px²，~105× | **545.29 ms** | **2042.90 ms** | 3.75× | 16.61 ms | 3.71 ms |

- **目标核对**："1920×1080、约 40,000 个三角形、ss=1、`addTriangle` 总耗时 < 150 ms"在
  `mesh-40k`（22.6–28.4 ms）与 `random-40k`（80.6–112 ms，多次运行）上都满足，并被断言；
  这两者就是 1080p 场景下 40k 三角形的典型工作量（铺满屏幕 1× 与随机小三角形约 1.6× 过绘制）。
- **重负载压力用例不满足 150 ms**：`stress-40k` 每个三角形平均约 1,150 px²、总覆盖约 46 M 像素
  （约 22× 屏幕过绘制）且 z 随机（深度测试分支最不可预测），1x 约 243–410 ms（波动），
  2x 约 0.75–0.97 s。它比目标工作量重一个数量级，仅作为伸缩性参考报告，不做 150 ms 断言。
  若实际场景的过绘制达到这个量级，帧时间应按 ~3–4 fps 预估。
- **2x 代价**：`addTriangle` 约为 1x 的 2.2–3.9×（内部像素 4×，但 1x 的小三角形有较多行/三角形
  固定开销被摊薄；一次运行中 random-40k 2x 出现 321 ms 的受扰值），另加 `image()` 的 2×2 降采样
  约 13–18 ms（3840×2160 → 1920×1080，只做一次）；`clear()` 在 2x 下约 9–23 ms
  （33 MB 颜色 + 33 MB 深度清零）。`image()` 在 1x 下是 O(1) 共享赋值。
- 加速来源：不透明路径的 SSE2 4 像素块（无 z 通过时整块跳过；纯标量版本在大三角形上约慢 10–30%，
  小三角形差距更小）、扫描线精确裁剪（内层循环无覆盖判定）、每像素仅 4 次属性加法；
  不透明颜色只在通过深度测试时计算。alpha 混合路径未做 SIMD（测试场景足够）。
- 说明：`image()` 的 2x 降采样与外层 `QPainter::drawImage` 的开销不在 `addTriangle` 目标内，
  集成时请计入帧预算（1080p 2x 约 15 ms 降采样 + 一次 8 MB 贴图绘制）。

## 已知限制

- **屏幕空间线性插值**：z 与 RGB 都按屏幕空间线性插值（需求如此）。对透视投影的大三角形，
  深度不是透视正确的（不插值 1/w）；若需要严格透视遮挡，调用方应按透视关系自行细分或改用
  1/w 作为 z（本模块约定 z 越大越近，屏幕空间线性）。RGB 在 sRGB 字节空间线性插值，
  **不做 gamma 校正**；若场值需要感知均匀的显示，请在色带映射（colormap）阶段处理。
- **1x 无抗锯齿**：边缘是硬台阶（top-left 规则保证不漏不重）。2x 是 2×2 盒式降采样，
  每条边最多引入 1/4、1/2、3/4 三档覆盖率，属于有限抗锯齿；不提供 4x/8x/MSAA。
- **共享顶点必须位级一致**：无裂缝/无重复绘制依赖相邻三角形共享边的顶点坐标完全相同，
  且边判定使用同一公式；若调用方为两个三角形分别计算投影坐标产生 1 ulp 差异，极端情况下
  边界像素可能归属不一致（视觉上最多 1 像素）。请复用同一份投影顶点数据。
- **等深规则**：常量 z 的三角形逐位精确（测试覆盖）。z 随顶点变化时，不透明内点用 float 插值、
  标量尾部/混合路径用 double 插值后转 float；数学上"相等"的两个不同三角化平面可能因 1 ulp
  差异分出先后（z-fighting 场景），不保证跨三角形的等深位级一致。
- **alpha 语义**：`alpha < 1`（含 0）通过深度测试就写深度，因此半透明三角形会遮挡其后提交的
  更远不透明几何（如需"透出后面"需调用方按从远到近提交或分图层）；`alpha == 0` 不写颜色但占
  深度（按 lead 规格）。混合不排序、不拆分，重叠半透明三角形的结果依赖提交顺序。
- **无裁剪矩形**：只有图像边界裁剪，没有 scissor/viewport 子矩形；没有纹理、光照、渐变、
  深度偏移（polygon offset）、雾等；没有背面剔除（两个朝向都画）。
- **极端坐标精度**：±1e9 跨屏薄片、±1e30 覆盖全屏等已测试通过；但双精度只有约 15–16 位有效
  数字，顶点在 ±1e30 且屏幕尺度特征为亚像素级的"细长楔形"在数学上无法准确求交，结果可能
  近似（不会崩溃/越界写）。坐标超过 float 范围（±3.4e38）会先被非有限检查拒绝。
- **尺寸与内存上限**：见"尺寸限制"；≥8K 输出或 >16 Mi 输出像素时 2x 会被自动降为 1x；
  >32 Mi 输出像素会按比例缩小（`outputWidth/Height` 反映实际尺寸）。
- **单线程、非重入**；`image()` 的首次 2x 降采样在调用线程执行；析构/构造会分配/释放
  ~16 MB（1x）或 ~75 MB（2x，1080p）缓冲，建议每帧复用同一实例并 `clear()`。
- **平台**：SSE2 不透明快路径仅 x86/x86_64（GCC/Clang `__SSE2__` 或 MSVC x64）；其它架构走
  等价标量实现（结果一致、较慢）。alpha 混合与 alpha=0 在所有平台都是标量。
- **`triangleCount()` 语义**：统计"被接受"的三角形（含随后全部被深度拒绝的），不是实际
  产生像素的三角形数；包围盒与画面相交但未盖住任何像素中心的三角形也计数。

## 给 WbMeshScene 的集成提示

1. **Point Data 着色**：在场景里对每个顶点用色带把场值映射成 sRGB `(r,g,b)`（0..255），
   面内颜色由光栅器在屏幕空间线性插值 → 连续平滑的场。边界面/切片多边形先三角化（凸多边形
   扇形即可），把三角化后的顶点（含颜色、深度）逐个 `addTriangle`。
2. **坐标**：顶点 x/y 必须是**最终 QImage 的输出像素坐标**（图像左上角为 (0,0)，y 向下）。
   若图像只覆盖视口的一部分或按 device pixel ratio 渲染，请先减去图像原点并缩放到输出像素。
3. **深度**：传相机空间深度（越大越近，与当前 `cam.z` 约定一致）。同一帧里所有要相互遮挡的
   几何（边界面、Slice、Clip）用同一个 `OFSurfaceRaster` 实例、同一深度约定提交，z-buffer
   自动处理遮挡；不透明几何的提交顺序不影响结果（等深时先画者保留），半透明请从远到近提交。
4. **每帧流程**：`raster.clear()` → 若干 `addTriangle(...)` → `QImage img = raster.image()` →
   `painter.drawImage(origin, img)`（`Format_ARGB32_Premultiplied` 可直接画，透明底不会盖住
   已有场景内容）。先画不透明几何，再画半透明几何；若只想要 1x 性能，用 `supersample=1`，
   需要平滑边缘时用 2x（帧预算约 +1 次 4× 像素光栅化 + ~15 ms 降采样）。
5. **性能预期**：1080p、40k 三角形、屏幕覆盖 1–2× 时 `addTriangle` 约 25–100 ms（本机），
   加上 `image()`/绘制后一般可交互；22× 过绘制的重场景约 0.25–0.4 s/帧，建议届时减少可见面
   或降低分辨率/关闭 2x。2x 时内存约 75 MB/实例，请复用实例。
6. **测试复用**：`main.cpp` 里的 `RefRaster` 与 `testDifferential()` 可作为行为规格参考；
   若需改动光栅器，先跑本测试确保 236 条断言与差分测试仍通过。

## 本次验证结论

- `qmake CONFIG+=release` + `mingw32-make -f Makefile.Release` 干净构建（无 warning），
  offscreen 运行完整测试：**236 checks, 0 failures，exit code 0**，约 15 s。
- 交付文件：`src/ofsurfaceraster.h`、`src/ofsurfaceraster.cpp`、`tests/surface_raster_check/`
  （`.pro`、`main.cpp`、`README.md`、`images/*.png`、`selftest.log`）。未改动 `.pro`、docs、
  `wbmeshscene.*` 或其它 `src` 文件。
