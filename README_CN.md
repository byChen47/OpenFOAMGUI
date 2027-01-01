# OpenFOAMworkbench v3.0 · OpenFOAM Workbench 2606

> **版本说明：** 当前发布版本为 **3.0**，是按用户要求由先前的 **3.9.0** 重新编号（renumbered from 3.9.0；功能、代码审计与安装包内容相同）。v3.8.1、v3.8.0、v3.7 等更早条目（含 2027-01-01 最初的 v3.0.0 条目）保留其历史版本号与数字。

面向 **OpenFOAM v2606（ESI / OpenCFD 发行版）** 重新制作的可视化工作台。界面参考 **Simcenter STAR-CCM+** 的工程软件组织方式：窗口标题栏固定显示 **OpenFOAM Workbench**；顶部是一条全宽 36 px Ribbon 标签条（右侧为算例芯片、运行时、搜索与 Commands）；左侧 **Workspace** 是只停靠左侧的面板，承载仿真树与 Runtime / Setup / Properties 设置页；中央标签区同时容纳一个或多个 **Mesh Scene** 与代码编辑器；Console 可停靠/浮动，停靠底部时只位于中央工作区下方。覆盖 **前处理 → 网格 → 物理与边界 → 求解 → 后处理** 的完整工作流，并具备 ParaView 风格的边界查看、**物理场可视化（Point/Cell Data、Contour 云图、Vectors 矢量云图）与流场后处理**、OpenFOAM 智能编辑和终端式补全。

> **v3.8.0 — 新外壳与多 Mesh Scene、分组数据条、Contour/Vectors、时间与视图锁定、透视/正交。** 窗口标题栏只显示 `OpenFOAM Workbench`（算例名仍在 Ribbon 右侧芯片）。Ribbon 全宽置顶，Workspace 改为左侧停靠面板；Console 停靠底部时只占中央工作区（Mesh Scene / 编辑器）下方，从 Workspace 右缘开始，仍可拖到任意边或浮动。中央标签区支持多个 **Mesh Scene**（`+` 按钮 / `Ctrl+Shift+N` 新建，`F2` 或双击重命名，右键菜单，可关闭，每个场景独立保存字段、时间、色带、表示、相机、Slice/Clip、锁定与边界颜色）。Mesh Scene 工具条改为 **VIEW / POST / EXPORT** 三组，数据条分为 **DATA / TIME / DISPLAY** 三行与平面行：时间条新增 `|◀ ◀ ▶/⏸ ▶ ▶|` 步进、帧索引、`max is N` 与 **Lock time**；**DISPLAY** 提供 **Field / Contour / Vectors** 三种表示——Contour 用 marching tetrahedra 生成 1–10 级等值线/等值面（`LEVELS`、单级 `ISO`、`OPACITY`），Vectors 按空间分箱选点绘制箭头（目标 140–680 个）（`DENSITY`、`SCALE`、`OPACITY`，底图变暗 40%）。底部视图条新增 **Persp/Ortho** 与 **Lock/Locked**（锁定后旋转/平移/缩放/轴视图全部禁用）。v3.7 的 Point/Cell Data、色带预设、Slice/Clip、Plot、动画、实时刷新、worker 与并行读取全部保留。

> **v3.8.1 — Files 树完整展示大量文件。** 修复大算例下 Files 树被截断的问题：子目录改为**懒加载**（首次展开才读取），取消 1,500 条目 / 深度 6 的小上限，改为 **100,000 条目 / 深度 32** 安全上限；`WbFileTree` 按像素滚动（`ScrollPerPixel`），内容溢出时显示竖向滚动条；Files 筛选会先载入所有未展开目录再递归过滤，因此能搜到折叠目录里的文件；实时刷新改为大文件树（>700 条目）**1500 ms**、小算例 500 ms，重建后保持展开/选中/滚动。真实教程 `damBreak/damBreak` 的 **1,777 个条目**（1,209 文件 + 568 目录；`postProcessing` 下只有 `sampleSets`：501 个时间目录 × `gauge_1.vtp`/`gauge_2.vtp` = 1,002 个文件）现可完整浏览、滚动与搜索，`system/`、根目录日志与 `postProcessing` 后半不再丢失。v3.8.0 的全部功能保留。

> **v3.0 — 全量代码审计与响应速度/可读性优化。** 本轮不改界面外观，重点在运行时、刷新与渲染性能：**Stop 改走 worker stdin**（`OFWB_STOP`/`OFWB_KILL`，不再启动 `wsl.exe`）——`stop()` 同步耗时约 **171–184 ms → 0 ms**，`stop → finished` **170–194 ms → 10–29 ms**，忽略 SIGTERM 时仍宽限 1.5 s 后升级 SIGKILL；**Console 大输出批处理**（16 ms / 最多 1,000 行，修复逐行删除的 O(n²)）——60k 行 / 4.32 MB 求解日志按 4 KB 分块 **26.2 s → 6.6 s**，整段 `appendRaw` **11.3 s → 16 ms**；**只读 Console 命令**（`echo`/`pwd`/`ls`/`cat`/`grep`/`foamListTimes` 等）成功完成时不再重载算例/场景；**非网格类求解/后处理“安静刷新”**（solver、postProcess、checkMesh 等）只重读场目录与当前场，保留相机、Lock time/Lock view、Field/Contour/Vectors、Slice/Clip 与隐藏边界，`icoFoam` + `postProcess` 工作流实测保留 Contour 并跟到 0.5；**Run Setup 的 workflow 勾选在 Apply/刷新/运行结束后保留**；Files 轮询仅在 Files 页可见且窗口未最小化时运行，签名改为每目录一次枚举（1,777 条目教程算例约 **93–108 → 56–66 ms**），筛选清除后恢复原展开状态；**软件光栅缓冲按场景复用**（1600×1000 Vectors/PointData **151–157 → 127–134 ms**，Field/PointData **110–111 → 88–97 ms**，Contour×4 **59–67 → 51–57 ms**）；场目录签名纳入 **size + mtime**（可检测原地重写），隐藏/最小化场景不轮询。最终构建 **2,659,328 字节 / 0 errors / 0 warnings / 54 个 `object_script` 条目、55 个对象（36 源码 + 17 moc + qrc_resources + Win32 resource），clean 83.4 s**；可执行文件已更名为 `OpenFOAMworkbench.exe`，重编号后的 3.0 构建时间为 2027-01-02 00:28:17（3.0.0.0）；截图未重拍（界面未变，旧截图状态栏仍显示 v3.8.x 文字）。

> **Windows 安装包与程序更名。** 程序、安装包与快捷方式现名 **OpenFOAMworkbench**：可执行文件 `OpenFOAMworkbench.exe`。窗口标题仍为 `OpenFOAM Workbench`；用户设置目录仍为 `%APPDATA%\OpenFOAMGUI\OpenFOAM Workbench.ini`（`QSettings` 组织名未变）；项目文件仍名 `OpenFOAMGUI.pro`；Debian 包名与安装命令仍为 `openfoamgui` / `/usr/bin/openfoamgui`。Inno Setup 6.7.1 安装包 `OpenFOAMworkbench-Setup-3.0.exe`（约 46 MB）默认装到 Program Files（安装时可选仅当前用户），包含 Qt 运行时、示例、`README.html`/`README_CN.html`、完整 `docs/` 与卸载项；安装器未签名（SmartScreen 可能提示未知发布者），向导仅英文，且不捆绑 OpenFOAM（求解仍需 WSL2 + 已安装 OpenFOAM）。

![OpenFOAM Workbench 3.8](docs/images/field_point_data.png)

*v3.8 发布版工作台打开 `examples/damBreak`（`alpha.water`，t = 0.5，Point Data，ISO）：窗口标题栏只显示 **OpenFOAM Workbench**；Ribbon 顶部全宽；左侧 Workspace 停靠面板；右侧工具条分为 VIEW / POST / EXPORT 三组；数据条分 DATA / TIME / DISPLAY 三行（`|◀ ◀ ▶ ▶ ▶|`、帧索引 10、`max is 10`、Lock time、Palette…/Labels…/Animation…）；底部视图条含 `Persp` 与 `Lock`。下方 Console 未打开。*

---

## 亮点

| 模块 | 说明 |
|------|------|
| **可折叠功能区** | 7 页：FILE / GEOMETRY / MESH / PHYSICS / RUN / RESULTS / VIEW。默认仅显示标签栏；点标签展开命令，**Commands / Hide** 收起，执行命令后自动收起 |
| **左侧统一面板** | **Workspace** 是只停靠左侧的 `QDockWidget`（无标题栏、不可拖动/关闭；默认宽 380 px、最小 340 px），**Simulation**、**Files**、**Runtime**、**Setup**、**Properties** 五个标签共用；通过 VIEW / RUN 功能区打开各设置页 |
| **仿真树（Simulation）** | 以 Case → Geometry → Mesh → Physics → Regions → Fields → Run → Results 组织算例；状态列显示网格数量、求解器、湍流模型、patch 类型、时间等 |
| **精简外壳与新图标** | 移除 46 px 深色品牌栏。Ribbon 以 `setMenuWidget()` 置于窗口顶部全宽（36 px）：左侧 FILE…VIEW，右侧算例芯片、运行时胶囊、搜索与 **Commands** 开关。**窗口标题栏固定为 `OpenFOAM Workbench`**，不含算例名/版本；算例名只在 Ribbon 芯片与场景标签 tooltip 中显示。新图标由蓝色圆角方块、白色网格立方体、液面波纹和琥珀色液滴组成（SVG 标志 + 多尺寸 `.ico`） |
| **文件浏览器（Files）** | VS Code 风格紧凑树：细 chevron、圆角悬停/选中、OpenFOAM 专用彩色图标——场文件（水滴）、字典（`controlDict`、`fvSchemes`、`blockMeshDict`、`*Properties` 等）、polyMesh 文件、Allrun 脚本、`.foam` 标记、代码/文本/日志；0、constant、system 自动展开，其它目录**懒加载**（首次展开才读取）；**不截断大算例**（安全上限 100,000 条目 / 32 层）；**按像素滚动**，内容溢出显示竖向滚动条；**筛选会载入未展开目录**，可搜到折叠文件；**实时刷新** 小算例 500 ms / 大树（>700 条目）1500 ms，新文件自动出现并保持展开、选中与滚动；双击或 **Enter** 打开文件；v3.0 起轮询只在 Files 页可见且窗口未最小化时运行（切回立即补齐），同算例签名未变时 `setCase` 不重建树，筛选清除后恢复原展开状态 |
| **三维网格场景** | 读取 `constant/polyMesh` 的真实边界补丁：默认**透视**渲染（FOV 32°，可切正交）、深度排序、光照、empty 幽灵面、轨道旋转/缩放/平移、线框、**Shape only**、**Boundaries** 边界列表（点击整行（色点除外）切换；All/None；点色点改边界颜色，**Reset** 恢复默认）、**Dimensions**、视图立方体、坐标轴、色带图例、PNG/JPEG 快照。顶部右侧工具条分为 **VIEW**（Boundaries / Dimensions / Shape only / Wireframe）、**POST**（Slice / Clip / Plot）、**EXPORT**（Export PNG）；场激活时网格自动取景到数据条与视图条之间的可用画布，Console 停靠时自动缩小以完整显示 |
| **多 Mesh Scene** | 中央标签区可同时打开多个 Mesh Scene：标签栏右上角 **+**、`Ctrl+Shift+N`、VIEW → Scenes → **New Mesh Scene**、命令面板或场景标签右键；`F2` / 双击标签 / 右键 **Rename Scene…** 改名（默认 `Mesh Scene`、`Mesh Scene 2`…）。每个场景独立保存字段、时间、Point/Cell、色带、表示（Field/Contour/Vectors）与参数、相机、Slice/Clip、锁定状态、边界可见性与颜色；新场景加载当前算例但默认 patch 颜色。单算例模型：打开/刷新/运行结束会同步到所有场景；至少保留一个场景。标签固定在编辑器标签之前 |
| **底部视图条** | Mesh Scene 底部的 ParaView 风格视图条（场景宽 ≥ 760、高 ≥ 360 时显示）：`+X −X +Y −Y +Z −Z \| ISO Fit ↺ ↻ \| Persp/Ortho \| Lock/Locked`——轴对齐视图、等轴测、适配、绕视图轴 ±90° roll、**透视/正交切换**、**锁定视图**；ViewCube、坐标轴与探针拾取同步；边界面板打开时自动左移避让，Console 停靠底部时位于其上方 |
| **透视 / 正交** | 默认 **Persp**（透视，相机 FOV 32°，近大远小）；点按切换 **Ortho**（正交，去掉 z 项平行投影）。网格、边界面、Slice/Clip、Contour、Vectors、探针拾取与 Plot 共用同一投影；不影响 ViewCube/坐标轴方向。3D 下可对照 `field_point_3d.png`（透视）与 `field_point_3d_ortho.png`（正交） |
| **物理场可视化（类似 ParaView）** | Mesh Scene 可按 ASCII `volScalarField` / `volVectorField` 着色：`alpha.water`、`p_rgh`、`p`、`U`（Magnitude / X / Y / Z）、`k`、`epsilon`、`nut`、`nuTilda` 等；**DATA** 在 **Point Data**（默认，逐顶点插值）与 **Cell Data**（逐 cell 平涂）间切换；**DISPLAY** 选择 **Field / Contour / Vectors**；**TIME** 行提供 `\|◀ ◀ ▶/⏸ ▶ ▶\|`、时间下拉、帧索引、`max is N`；**Palette…** 打开 16 个 ParaView 风格预设的 **Choose Preset**（搜索、Invert），**Labels…** 改图例标签颜色（默认 Cool to Warm、`#E8F2FF`）；色带显示场名、时间与范围。2D 网格自动切到 +Z 正视图；**场目录每 900 ms 实时刷新**，新时间目录自动进入 TIME 且不重置相机/Slice/Clip/Plot。**并行算例**：自动合并 `processor0…N` 的网格与场，状态栏/HUD 显示 `parallel ×N` |
| **Contour 云图 / Vectors 矢量云图** | **Contour**：`src/offielddisplay.*` 对每个单元做“质心 + 面扇形”四面体化并 marching tetrahedra，在点数据顶点值之间插值；`LEVELS` 1–10 级等值（默认 4，`min + range×(i+1)/(levels+1)`），`LEVELS=1` 时出现 `ISO` 滑块；`OPACITY` 控制透明度；每级按该 iso 值在色带上的颜色（含 Invert）着色，图例 `t = 0.5 · Contour ×4 · Cool to Warm`；3D 为等值面，2D 薄层读作等值线。**Vectors**：在 3D/2D 空间分箱选点绘制 24 三角形箭头（`DENSITY` 1–10 默认 5 → 目标 80+60×density 即 140–680 个；`SCALE` 0.2×–5.0× 默认 3.0×；`OPACITY`），箭头方向=单元向量、长度按 `sqrt(\|U\|/max)` 压缩、颜色取活动标量并在色带上提亮暗端，底图压暗到 40%；图例 `t = 0.5 · Vectors · Cool to Warm`；仅向量场可用。两者关闭 Slice/Clip/Plot，可叠加 Wireframe/Shape only（Vectors） |
| **时间与视图锁定** | **Lock time**（按钮变 `Time locked`）：冻结当前时间，时间下拉/步进/播放/帧索引禁用、播放停止；场目录实时刷新时保持当前时间（`max is` 更新），当前时间被删除时回退最新；切换字段尽量保持同一时间值。**Lock view**（变 `Locked`）：禁用拖拽旋转/平移、滚轮缩放、双击 Fit、轴视图/ISO/Fit/滚转与 Persp/Ortho；改场/时间/显示、图例改色与 Plot 探针点击仍可用。两者互相独立、每场景独立、不写 INI、新算例/清除算例时重置，且不阻止 Snapshot/Animation |
| **后处理：Slice / Clip / Plot / 动画** | 工具栏 **Slice**：轴对齐平面（X/Y/Z + 位置滑块）切割单元，显示带场颜色的截面；**Clip**：保留平面一侧并显示裁剪后的边界面与切面，可 **Invert**、遵循隐藏边界；两者在 **Point Data** 下按顶点值做光照插值（图例 `SLICE Z = … · Point`），**Cell Data** 下保持逐 cell 平涂。**Plot**：遍历全部时间目录绘制 **Min / Mean / Max** 曲线，点击网格放置探针单元、**Export CSV…**。**Animation…**：导出 **GIF 动画**（内置 GIF89a/256 色/LZW/循环，默认 960 px、250 ms/帧）或 **PNG 帧序列**。Slice/Clip/Plot 仅适用于 **Field** 表示，切到 Contour/Vectors 会自动关闭并禁用 |
| **上下文属性页** | 通过 VIEW 功能区在左侧打开；随树节点显示 Case 概览、网格统计、求解器、湍流/输运、边界条件（读取 0/U、0/p 的 type）、字段、运行控制、结果 |
| **Run Setup** | 通过 RUN / VIEW 功能区在左侧打开：求解器与并行核数、时间参数、工作流步骤、实时命令预览；显式 **Apply to dictionaries** 写回 `controlDict`/`decomposeParDict` |
| **运行工作流** | Run Solver / Run Workflow / Stop：`blockMesh → checkMesh → decomposePar → solver (-parallel) → reconstructPar → postProcess` 可勾选执行；每一步实时显示命令与输出，失败即停止 |
| **智能刷新与运行编辑** | 只读 Console 命令（`echo`/`pwd`/`ls`/`cat`/`grep`/`foamListTimes` 等，可 `; \| &` 组合）成功时不触发算例/场景重载；非网格类求解/后处理成功结束采用**安静刷新**：只重读场目录与当前场，保留相机、Lock time/Lock view、Field/Contour/Vectors、Slice/Clip 与隐藏边界；以 `blockMesh`/`snappyHexMesh`/`renumberMesh` 为末步的工作流、其他单项命令、非只读 Console、失败或停止、F5 与清理时间目录仍全量重载。**Run Setup 的 workflow 勾选与未应用编辑在 Apply/刷新/运行结束后保留**（`dirty` 在打开/关闭算例时清零），Apply 后状态栏提示 `Settings applied. Review the command preview, then start.` |
| **可停靠 Console** | Console 是可停靠/可浮动的 `QDockWidget`：默认隐藏、停靠底部；**底部停靠时只位于中央工作区（Mesh Scene / 编辑器标签）下方，从 Workspace 右缘开始，不延伸到 Workspace 下面**（Workspace 占满左侧全高）。状态栏 **Console**、**Ctrl+\`** 或 VIEW › Output 调出，运行命令时自动显示。拖标题栏可停靠到左/右/上/下或拖出成独立浮窗，双击标题栏浮动/回停；标题栏 × 与状态栏按钮同步；停靠位置/浮窗几何写入用户 INI，下次启动恢复（保持隐藏），**Reset layout** 回到底部并隐藏。**点击 Console 任意位置即可直接输入**（类似 Windows Terminal）；Shift+拖动仍可选择日志。深色彩色日志、时间戳、进度、计时、停止、清空、保存日志、历史记录；**Tab 补全** 命令、`-选项`、文件与目录；命令结束后输入框自动恢复焦点；v3.0 起 Stop 经 worker stdin 发送（不阻塞 UI），大输出按 16 ms / 最多 1,000 行批量合并（60k 行日志 4 KB 分块 26.2 s → 6.6 s） |
| **New Case** | 从 v2606 模板创建：Lid-driven cavity（icoFoam，来自随附 v2606 教程）、Plane channel（simpleFoam 稳态层流）、Blank skeleton；已生成网格的示例案例可直接打开 |
| **WSL 运行时** | Windows 下通过 `wsl.exe` 直接执行命令；启动时在后台线程扫描 WSL 发行版与 OpenFOAM bashrc、验证 `blockMesh`，只保存验证通过的环境。**持久化命令 worker**：`warmUp()` 在 WSL 中启动常驻 `bash --noprofile --norc`，bashrc 只 source 一次；每条命令以 base64 脚本经 stdin 发送、在独立进程组中运行并流式回传，`echo` 热态中位约 21 ms（多轮 15–23 ms；旧路径约 0.7–1.0 s）；worker 未就绪/启动失败/运行中退出自动回退 legacy；`OFWB_RUNTIME_DIAGNOSTICS=1` 输出 `[worker] …` 诊断行，`OFWB_RUNTIME_LEGACY=1` 强制旧路径。盘符路径直接映射到 `/mnt/<drive>`，不再额外调用 `wslpath`。**Auto-detect** 与 **Test & apply** 都在左侧 Runtime 标签内 |
| **命令面板与命令参考** | `Ctrl+K` 搜索并执行：13 个 v2606 常用命令、工作区操作、最近案例、当前案例文件。**Reference**（VIEW 或 RUN 功能区、或命令面板）打开可搜索的 69 条命令参考，按 Mesh / Parallel / Solvers / Post / Utility / Script / Shell 分组，并把选中命令插入控制台 |
| **内建字典编辑** | Physics 页与属性面板直接打开 `turbulenceProperties`、`transportProperties`、`fvSchemes`、`fvSolution`、`0/U`、`0/p` 等文件，使用带 OpenFOAM 语法高亮、查找替换与 **按当前字典的上下文补全** 的代码编辑器；补全采用 VS Code Light+ 风格卡片：彩色键/值/指令类型块、已输入前缀高亮、右侧类型名与自适应宽度；**在关键词后按空格弹出该关键词的可选设置**（来自随附 vscode-openfoam 补全引擎：59 个文件、1,040 个关键词、12,475 个候选），继续输入即过滤，Tab/Enter/空格接受 |
| **更耐看的编辑器** | 柔和蓝 / 青绿 / 赭黄 / 陶土棕语法配色，以中等字重替代粗体；当前行行号高亮、细分隔线与重新设计的补全弹窗 |

![Console 停靠在中央工作区下方](docs/images/console_dock.png)

*Console 停靠在底部时只占中央工作区下方（从 Workspace 右缘开始，不延伸到 Workspace 下面）；`damBreak` 的 `alpha.water` 以 Point Data 显示，底部视图条位于 Console 上方，右下为 Boundaries 面板。*

![多个 Mesh Scene](docs/images/mesh_scene_multi.png)

*两个 Mesh Scene 标签：`Mesh Scene` 与重命名后的 `Velocity Vectors`（后者显示 `U` 的 Vectors 表示）；Console 在中央区域下方；日志显示 `Added Mesh Scene` 与 `Renamed Mesh Scene`。场景标签始终排在编辑器标签之前，多于一个时带关闭按钮。*

![Contour 云图](docs/images/mesh_scene_contour.png)

*`examples/damBreak` 的 `alpha.water` 在 t = 0.5 的 **Contour** 表示：LEVELS = 4 的等值线穿过 2D 单元层，OPACITY = 100%；Contour 固定使用 Point Data 顶点插值，DATA 下拉禁用；图例副标题 `t = 0.5 · Contour ×4 · Cool to Warm`。*

![Vectors 矢量云图](docs/images/mesh_scene_vectors.png)

*同一算例的 `U` 在 **Vectors** 表示：DENSITY = 5（默认 379 个箭头）、SCALE = 3.0×、OPACITY = 100%；箭头居于单元中心并沿局部速度方向，底图压暗到 40% 以突出箭头；图例副标题 `t = 0.5 · Vectors · Cool to Warm`。*

![时间锁定与视图锁定](docs/images/mesh_scene_locks.png)

*同时打开 **Lock time**（按钮变 `Time locked`，时间步进/下拉/帧索引禁用）与 **Lock view**（按钮变 `Locked`，视图条全部控件灰显）；此时仍可改场、时间、显示表示，或点击图例/Plot 探针。*

![物理场 — Cell Data 对照](docs/images/field_cell_data.png)

*同一 `damBreak` 视角切换 **DATA → Cell Data**：每个 cell 保持单一颜色，可见方块状 cell 色块；图例副标题 `t = 0.5 · Cell Data · Cool to Warm`。*

![色带预设](docs/images/colormap_presets.png)

*ParaView 风格的 **Choose Preset** 对话框：两列卡片、渐变条、搜索过滤、**Invert** 与底部预览；共 16 个预设，当前选中 Cool to Warm。点 **Palette…** 或左键点图例打开。*

![Files 文件树（1,777 条目的真实教程算例）](docs/images/files_tree.png)

*Files 树在真实教程 `OpenFOAM-v2606/.../damBreak/damBreak`（1,777 条目：1,209 文件 + 568 目录；`postProcessing/sampleSets` 501 个时间目录 × 2 个 `.vtp` = 1,002 个文件）上的 v3.8.1 实拍：`postProcessing → sampleSets` 已展开并滚动到尾部，`system` 展开显示 7 个文件（`blockMeshDict`、`controlDict`、`decomposeParDict`、`fvSchemes`、`fvSolution`、`sampling`、`setFieldsDict`），根目录的 `Allclean`、`Allrun`、`f.foam`、`log.blockMesh`、`log.interFoam`、`log.setFields` 全部可见；右侧竖向滚动条表明大树可滚动。状态栏 `Workbench 3.8.1`、窗口标题 `OpenFOAM Workbench`。*

![编辑器补全](docs/images/editor_completion.png)

*`controlDict` 中的 VS Code 风格补全卡片：已输入的 `write` 高亮，K/= 类型块区分键与值，右侧显示建议类型；Tab / Enter 接受，Esc 关闭，Ctrl+Space 重新打开。*

![关键词设置补全](docs/images/editor_settings.png)

*在 `controlDict` 第 58 行键入 `writeControl` 后按空格：弹出该关键词的可选设置 `timeStep / runTime / adjustableRunTime / clockTime / cpuTime / adjustable / writeTime / onEnd`，右侧标出类型（`write control` / `Value`）。该候选表由随附 vscode-openfoam 补全引擎生成。*

![边界条件设置补全](docs/images/editor_bc_settings.png)

*`0/U` 中输入 `type fixed`：从该文件 `type` 的 269 个边界条件候选中过滤出 `fixedEnergy / fixedFace / fixedFluxPressure / …`，右侧类型为 `boundary condition`；继续输入或按 Tab/Enter/空格接受。*

![Physics 与 U 场编辑器](docs/images/physics_editor.png)

*`0/U` 在接近全高的编辑器中打开，显示柔和语法配色；功能区已收起、Console 隐藏。*

---

## 快速开始

### 1. 运行

Windows 上可使用**安装版**或**便携版**：安装版通过开始菜单 **OpenFOAMworkbench**（或安装目录下的 `OpenFOAMworkbench.exe`）启动；便携版位于 `release/OpenFOAMworkbench.exe`（Qt 运行时 DLL 与插件已随目录提供）。首次启动进入欢迎工作区。

- **Windows 安装包**：运行 `OpenFOAMworkbench-Setup-3.0.exe`（约 46 MB；Inno Setup 6.7.1，64 位 Win10 1809+/Win11）。默认安装到 Program Files（需管理员；向导中可选择仅当前用户，静默可用 `/CURRENTUSER`）。创建开始菜单文件夹 **OpenFOAMworkbench**（OpenFOAMworkbench、Documentation (English)、Documentation (Chinese)、Installation Notes、Sample Cases、Uninstall OpenFOAMworkbench）与可选桌面快捷方式。安装内容：`OpenFOAMworkbench.exe`、Qt6 运行时/插件、`examples/`（lidDrivenCavity、damBreak）、由 README 渲染的 `README.html` / `README_CN.html`、原始 `README.md`/`README_CN.md`/`CHANGELOG.md`、`INSTALL.txt`、`THIRD-PARTY-NOTICES.txt` 与完整 `docs/`（含截图）。卸载可在“设置 → 应用”或开始菜单 **Uninstall OpenFOAMworkbench**；卸载会移除安装目录、快捷方式与卸载项，但**保留用户 INI**。安装器**未签名**（SmartScreen 可能提示未知发布者），向导仅英文（文档有中英文 HTML）；**不捆绑 OpenFOAM solver**，运行求解仍需 WSL2 + 已安装 OpenFOAM。

- **Open Case**：选择算例目录；若选中的是教程父目录，会自动寻找一层内的有效算例。
- **New Case**：选择模板、名称与父目录，立即生成完整算例文件（保留为次级操作）。
- **Sample Case / Explore lid-driven cavity**：打开 `examples/lidDrivenCavity`（已含 400 cells 的真实 ASCII polyMesh），可直接看三维网格。
- **场可视化示例**：打开 `examples/damBreak`（或通过 **Open Case** 选择它），可直接查看 `alpha.water`、`p_rgh`、`U` 等真实 `interFoam` 结果（t = 0 … 0.5 s）。

![New Case](docs/images/new_case_dialog.png)

*New Case：从随附的 v2606 模板创建并打开算例。*

### 2. WSL 中的 OpenFOAM — 自动识别

首次启动无需配置。顶部标签条右侧的运行时胶囊先显示 **Checking WSL…**，找到并验证 OpenFOAM 后变绿；整个过程在后台线程执行，不阻塞界面。启动扫描流程：

1. 通过 `wsl.exe -l -q` 列出已安装的 WSL 发行版；
2. 在每个发行版内依次查找 `/opt/openfoam2606`、`/usr/lib/openfoam/openfoam2606`、`/opt/openfoam*`、`/usr/lib/openfoam/*`、`~/OpenFOAM/OpenFOAM-v2606`、`~/OpenFOAM/openfoam2606`，最后是 `~/OpenFOAM/OpenFOAM-v*` — 优先 v2606，同时也接受其他已安装且带经典求解器的 OpenFOAM；
3. 加载 bashrc、验证 `blockMesh` 可执行后保存配置。

点击运行时胶囊、**File › Runtime** 或 Run Setup 中的 **Configure**，都会切到左侧 **Runtime** 标签。可查看/修改 WSL 发行版、bashrc 与显示名称，再点 **Auto-detect** 或 **Test & apply**。测试失败不会覆盖已有可用连接。

Linux 上同一标签改为编辑本地 shell 与 bashrc。运行时仅负责执行命令；不包含 OpenFOAM 求解器本体。

![Runtime 面板](docs/images/runtime_panel.png)

*左侧 Runtime 标签已连接真实的 WSL OpenFOAM v2206；设置不再弹出模态对话框。*

> **本机验证说明**：本机 WSL 中实际安装了 **OpenFOAM v2206**（只有 v2606 源码，没有 v2606 可执行文件）。首次启动自动识别到了 v2206 的 bashrc，并通过 WSL 真实跑通了 `blockMesh`、`checkMesh` 和 `icoFoam` 工作流。`tests/mock-openfoam` 测试运行时仍保留，用于确定性的 UI 回归测试。安装 v2606 后会自动优先使用 v2606 路径和命令目录。

### 3. 运行算例

1. 打开或创建算例；无网格时 Mesh 场景会提示 “Mesh not generated”，可直接点击 **Generate mesh with blockMesh**；
2. 通过 **RUN › Run Setup** 打开左侧 Setup 页，选择 Application、是否并行、时间参数与工作流步骤，点击 **Apply to dictionaries** 把修改写回算例；Apply、刷新与运行结束后 workflow 勾选与未应用编辑会保留（状态栏提示 `Settings applied. Review the command preview, then start.`）；
3. 在 RUN 功能区或左侧 Setup 页点击 **Run Solver** 或 **Run Workflow**；必要时界面会提示先应用未写入的设置；
4. Console 自动显示（恢复上次的停靠位置或浮窗几何）并输出命令、日志与进度；可用状态栏 **Console**、**Ctrl+\`** 或标题栏 × 收起，拖动标题栏可改停靠边或拖出成浮窗，**Reset layout** 回到底部并隐藏；运行中可随时 Stop（经 worker stdin 发送，不阻塞界面，`stop → finished` 约 10–29 ms）。只读 Console 命令（`echo`、`pwd`、`ls`、`foamListTimes` 等）成功完成时不会触发算例/场景重载；非网格类求解/后处理（如 `icoFoam`、`postProcess`）成功结束时采用**安静刷新**：只重读场目录与当前场，保留相机、锁定、Contour/Vectors、Slice/Clip 与隐藏边界；带 `blockMesh`/`snappyHexMesh`/`renumberMesh` 末步的工作流、F5、失败或停止仍全量重载并重置视图；
5. 在 **Results** 页使用 ParaView、Write VTK、Post-process、Save Log、Open Case Folder。

![运行设置](docs/images/run_setup.png)

![无网格状态](docs/images/no_mesh.png)

### 4. 边界、补全与命令参考

**查看不同边界。** 在 Mesh 场景点击 **Boundaries** 打开右下角边界列表。每行包含 patch 颜色点、复选框、patch 名称、类型与面数。**点击该行除色点之外的任意位置**——名称、类型/面数或空白处——即可切换该 patch；复选框本身仍是键盘/辅助功能可用的 Toggle。**色点现在是按钮**：点击打开取色对话框（标题 `Boundary colour — <patch>`），改色会同步更新色点、图例与场景中该 patch 的边界面；标题栏 **Reset** 恢复默认色。改色在切换场（None 再回来）与 F5 重载网格后保留；新建/重新打开算例（含运行后刷新）会清空 override。隐藏的 patch 会同时从着色网格、线框、Shape only 与物理场视图中消失；**All** / **None** 批量控制，HUD 会显示 “2 of 3 patches” 这样的可见比例。关闭列表后回到紧凑彩色图例，且同样只显示当前可见的 patch。**Dimensions** 开关控制 `Domain size … · Volume …` 这一行，它来自网格包围盒；OpenFOAM 几何本身无单位，因此这里也不带单位，数值表示整个计算域尺寸而不是网格单元尺寸。

**控制台 Tab 补全。** 在 Console 命令行按 **Tab**：

- 光标位于命令位置时，从 69 条命令中补全（工具、经典求解器、Allrun 辅助函数、Shell 内置命令）；
- 命令后输入 `-`，列出该命令的选项以及通用 OpenFOAM 选项，并附简短说明；
- 在 `-case`、`-dict`、`-time`、`cd` 或普通参数位置，补全当前算例的文件与目录（`0/`、`constant/`、`system/`、`0/U` 等），也支持 `constant/` 这类相对路径；
- 在 `mpirun` / `runApplication` / `runParallel` / `foamJob` 之后，下一参数会提示命令名。

只有一个匹配时立即补全并补空格；多个匹配时弹出列表：Tab / Shift+Tab / ↑ / ↓ 循环，Enter 接受并运行，Esc 关闭。**点击 Console 任意位置**——日志区、标题栏、输入栏或背景——都会把焦点切到命令行，可以直接打字，像 Windows Terminal 一样；Shift+拖动仍可选择日志，工具按钮不再抢焦点。命令结束后控制台输入框会自动恢复焦点，连续输入命令不必再次点击。命令由 WSL 中的常驻 worker 执行：应用启动（或运行时配置生效）时 `warmUp()` 启动 `bash --noprofile --norc` 并在其中 source 一次 OpenFOAM bashrc，之后每条命令以 base64 脚本经 stdin 发送、在独立进程组中运行并流式回传；本机热态 `echo hello` 中位约 21 ms（多轮 15–23 ms；lead 复跑 22/19/23 ms），旧路径约 0.7–1.0 s。冷 WSL 下 worker 就绪约 15.9 s（boot 超时 30 s），就绪前的命令自动走旧路径（冷启动场景实测一次约 6 s）；可在启动工作台前设置 `OFWB_RUNTIME_DIAGNOSTICS=1`，Console 会输出 `[worker] ready pid=… after … ms`、`[worker] dispatch via=worker|legacy …`；设置 `OFWB_RUNTIME_LEGACY=1` 可强制旧路径。停止命令会终止整个进程组（含后台子进程），worker 本身保留，下一条命令仍可立即执行；应用退出时清理 worker 与子进程。v3.0 起 Stop 只向 worker stdin 写 `OFWB_STOP`/`OFWB_KILL` 一行（不再启动 `wsl.exe`），`stop()` 同步耗时约 0 ms、`stop → finished` 约 10–29 ms；成功完成的只读 Console 命令（`echo`、`pwd`、`ls`、`cat`、`head`、`tail`、`grep`、`foamListTimes` 等，可 `; | &` 组合）不会触发算例/场景重载，而重定向、命令替换、`env <cmd>`、`foamListTimes -rm` 等保守回退到完整刷新。Console 对大输出按 16 ms / 最多 1,000 行批量合并（60k 行求解日志 4 KB 分块 26.2 s → 6.6 s；单大块同步 11.3 s → 16 ms；块上限 5,500）。

**编辑器自动提示。** 打开算例字典后开始输入键或值，OpenFOAM 文件在输入 1 个字符后即可弹出 VS Code 风格的补全卡片：先列当前文件专属词，再列共享词；键、值、指令、变量有不同颜色的类型块和右侧类型名（Key / Value / Directive / Variable / C++ / OpenFOAM），已输入前缀高亮。`controlDict` 会提示 `writeControl`、`writeInterval`、`startFrom` 等；`U` 会提示其边界项；`fvSchemes`、`fvSolution`、`blockMeshDict`、`snappyHexMeshDict`、`transportProperties`、`turbulenceProperties`、`decomposeParDict` 等 59 个文件键都有各自的列表。Tab 或 Enter 接受，Esc 关闭，`Ctrl+Space` 可对当前词重新打开建议；`//` 行注释内不会弹出。`0/`、数字时间目录、`constant/`、`system/` 下新建或空文件也会被识别为 OpenFOAM 字典，因此新建内容时立刻就有高亮和补全。数据由 `tools/generate_openfoam_intellisense.py` 从 `../vscode-openfoam`（v2606 教程/源码关键词索引与补全引擎）生成，59 个文件键和 713 个共享词直接嵌入程序，无需额外安装扩展或数据。

**关键词后按空格 → 可选设置。** 在字典中键入一个关键词后按 **空格**（如 `writeControl `、`application `、`startFrom `、`type `、`value `、`solver `、`method `、`transportModel `、`default `），会弹出**该文件、该关键词**的设置值列表，而不是全文件词表：`writeControl` → `timeStep / runTime / adjustableRunTime / clockTime / cpuTime …`；`startFrom` → `startTime / firstTime / latestTime`；`stopAt` → `endTime / writeNow / noWriteNow / nextWrite`；`0/U` 的 `type` → 269 个边界条件（`fixedValue`、`zeroGradient`、`noSlip`、`movingWallVelocity`、`inletOutlet`…），`value` → `uniform 0 / uniform (0 0 0) / nonuniform List<scalar>`；`fvSchemes` 的 `default`、`div(phi,U)` 等键 → `steadyState / Euler / backward / Gauss linear / bounded Gauss upwind …`；`fvSolution` → `solver`（GAMG、PBiCGStab、PCG、smoothSolver…）、`preconditioner`、`smoother`；`decomposeParDict` → `method`（scotch、hierarchical、simple、metis、manual…）；`transportProperties` → `transportModel`；`blockMeshDict` → `type`（patch/wall/empty/symmetry/cyclic…）。右侧显示候选项的类型名（`solver · incompressible`、`boundary condition`、`write control`、`boolean`、`ddt scheme`…）。继续输入字母会即时过滤（`type fixed`、`writeControl a`）；**Tab / Enter / 空格** 接受，Esc 关闭；多词值（`uniform (0 0 0)`、`bounded Gauss upwind`）整体插入；数值型键（`endTime`、`deltaT`、`writeInterval`、`tolerance`…）没有候选、不会弹出。设置表同样由随附 vscode-openfoam 补全引擎（`out/core/completions.js` 等）在 v2606 真实教程文件与合成字典上下文上采集，并与关键词索引的 observed values 合并：JSON 共 949,689 字节，含 **59 个文件的 1,040 个关键词 / 12,475 个候选**与 542 个全局关键词 / 3,875 个候选，可用 `python tools/generate_openfoam_intellisense.py` 可复现地重建。

**Files 文件树。** **Files** 侧栏采用 VS Code 风格紧凑树：细 chevron、23 px 行高、圆角悬停/选中，以及 OpenFOAM 专用彩色图标（场文件、字典、polyMesh 数据、Allrun 脚本、`.foam` 标记、文本/日志）。`0/`、`constant/`、`system/` 随算例自动展开（并预先显示其直接子目录，如 `constant/polyMesh`）；数字结果目录、`0.orig`、`postProcessing`、`sampleSets` 等其它目录默认折叠，采用**懒加载**：首次展开时才读取子项，空目录或仅隐藏项目录不显示展开箭头；文件/目录 tooltip 显示相对路径。**不截断大算例**：取消了原来的 1,500 条目 / 深度 6 上限，安全上限为 100,000 条目 / 深度 32，真实算例（如教程 `damBreak/damBreak` 的 1,777 条目：1,209 文件 + 568 目录，其中 `postProcessing/sampleSets` 501 个时间目录 × 2 个 `.vtp` = 1,002 个文件）可完整浏览。文件树按像素滚动（`ScrollPerPixel`），内容溢出时右侧出现竖向滚动条；列宽随面板、不启用横向滚动。双击文件，或选中后按 **Enter** 即可在编辑器中打开。**筛选**：在 Files 搜索框输入过滤词时，会先按需载入所有未展开目录（不改变展开状态）再递归过滤，因此能搜到折叠目录里的文件（如 `gauge_2` 共匹配 501 个 `postProcessing/sampleSets/<各时间>/gauge_2.vtp`，UI 一次可见约 27 行，并自动展开祖先）；清空后恢复。**实时刷新**：`fileTreeSignature()` 只比较路径（不看内容、大小或修改时间，跳过隐藏项与根目录 `processor0`，安全上限 100,000 条目 / 深度 32），有新增或删除才重建，并保存、恢复展开状态、选中路径与滚动位置（懒加载下会先按需载入展开目录、祖先链与选中项所在路径）；日志内容追加不会触发重建。轮询周期自适应：小算例 500 ms，大文件树（>700 条目）1500 ms；实测 1,777 条目算例外部新增文件约 2–3 s 内出现，展开/选中/滚动保持。v3.0 起：轮询只在 Files 页可见且窗口未最小化时运行（切回 Files 立即补齐）；同算例且签名未变时 `setCase` 跳过重建（保留展开/选中/滚动）；筛选清除后恢复筛选前的展开状态，按需全载每个筛选会话只做一次；目录签名改为每目录一次枚举（1,777 条目教程算例约 93–108 ms → 56–66 ms，约 -40%）；双击/Enter 只切换一次展开，恢复展开时不再自动展开用户展开的顶层目录的直接子目录。

**命令参考。** 打开 **VIEW › Reference**、**RUN › Reference**，或在 `Ctrl+K` 中选择 **OpenFOAM Command Reference…**。对话框把 69 条命令分为 Mesh、Parallel、Solvers、Post、Utility、Script、Shell 七类，列出用法与说明。搜索支持多个关键词（`mesh check`、`-case`、`parallel`、`decompose`），并实时显示各类匹配数。双击一行，或选中后点击 **Insert into console**，控制台会打开并填入命令（末尾带空格），可直接运行。控制台 Tab 补全与命令参考共用同一份目录。

![OpenFOAM Command Reference](docs/images/command_reference.png)

*OpenFOAM Command Reference：7 类共 69 条命令、实时搜索与“插入控制台”；VIEW › Reference、RUN › Reference 与命令面板打开同一个窗口。*

### 5. 物理场可视化与流场后处理 — 像 ParaView 一样查看 damBreak 算例

Mesh Scene 不仅能按边界 patch 着色，还能读取 OpenFOAM 场文件，按物理量着色，并完成 Point/Cell Data 切换、Field/Contour/Vectors 三种表示、时间步进与锁定、视图锁定、透视/正交、并行合并、Slice/Clip、时间曲线与动画导出：

1. 打开一个带结果时间目录（或至少有 0/ 初始场）的算例。随包示例 **`examples/damBreak`** 已为此准备好：它基于 `OpenFOAM-v2606/tutorials/multiphase/interFoam/RAS/damBreak/damBreak`，在 WSL 用 OpenFOAM v2206 运行到 t = 0.5 s（writeInterval 0.05，ASCII），带 0/、0.05 … 0.5 与日志。原始教程路径只有 `0.orig`；运行其 `Allrun`（或把 `0.orig` 复制为 `0/` 后执行 `blockMesh`、`setFields`、`interFoam`）生成结果后，工作台同样会列出这些场。
2. 在 **Mesh Scene** 的 **FIELD** 中选择场：`alpha.water`、`p_rgh`、`p`、`U`、`k`、`epsilon`、`nut`、`nuTilda` 等算例中存在的标量/向量场都会列出；`None — patch colours` 恢复边界配色。对于 `U` 等向量场，在 **COMP** 中选择 **Magnitude / X / Y / Z**。
3. **TIME 行与 Lock time。** 数据条第 2 行是时间控件：`|◀`（首）、`◀`（上一个）、`▶/⏸`（播放/暂停，每 450 ms 前进一个时间目录并循环）、`▶`（下一个）、`▶|`（末）；时间下拉选择目录；0-based 帧索引可直接输入（范围 `0 … max is N`，N = 时间数 − 1）。默认选中包含该场的最新目录。点 **Lock time** 冻结当前时间（按钮变 `Time locked`）：时间下拉/步进/播放/帧索引禁用、播放停止；场目录实时刷新时当前时间保持不变（`max is` 随新目录更新），若当前时间目录被删除则回退到最新可用；锁定时切换字段尽量保持同一时间值，否则使用最新时间。实测：`◀` 从 0.5 → 0.45、帧 9、`max is 10`；锁定后出现 `0.55` 时保持 0.5（`max is 11`），解锁后用 `▶|` 到 0.55，删除 0.55 后自动回 0.5。
4. **DATA：Point Data / Cell Data。** 数据条第 1 行的 **DATA** 下拉默认 **Point Data**：先由相邻单元值按面出现次数平均出每个网格顶点的值，再在边界面内做顶点插值（Gouraud），得到平滑连续的场；切到 **Cell Data** 则每个 cell 保持单一颜色（v3.6 的原有行为），图例副标题为 `t = 0.5 · Cell Data · Cool to Warm`。左侧图例显示场名、分量、时间、最小/最大值与刻度；**Wireframe** 仍按 Cell Data 颜色画边。对于只有一个单元厚度的 2D 网格，首次选场时相机自动切到 +Z 正视图；仍可拖动、滚轮缩放与 **Fit view**。**Shape only** 得到无网格线、无地面网格的平滑热图，**Boundaries** 可隐藏任意壁面或前后平面。
5. **DISPLAY：Field / Contour / Vectors。** 第 3 行 **DISPLAY** 选择表示，下方的上下文控件随表示变化：
   - **Field**：Point/Cell Data 的边界面着色；Slice/Clip/Plot 只在此表示可用。
   - **Contour**：`LEVELS`（1–10，默认 4）生成等值线/等值面，等值位置为 `min + range×(i+1)/(levels+1)`（默认 4 级 → 0.2/0.4/0.6/0.8）；`LEVELS=1` 时出现 `ISO` 滑块（0–1000 映射到 [min,max]，右侧显示实际值，默认中值）；`OPACITY` 0–100% 控制透明度。每级按该 iso 值在色带上的颜色着色（含 Invert）；3D 为等值面、2D 薄层读作等值线（`mesh_scene_contour.png` / `mesh_scene_contour_3d.png`）。Contour 固定使用 Point Data 顶点插值，**DATA 下拉禁用**；图例 `t = 0.5 · Contour ×4 · Cool to Warm`。
   - **Vectors**：仅向量场（`U` 等）可用；`DENSITY` 1–10（默认 5，目标箭头数 `80+60×density` = 140–680，damBreak 默认 379 个）、`SCALE` 0.2×–5.0×（默认 3.0×）、`OPACITY` 0–100%。箭头位于单元中心、方向为单元向量，长度按 `sqrt(|U|/max|U|)` 压缩；底图压暗到 40%，箭头取活动标量（默认 |U|，或 X/Y/Z 分量）的色带颜色并提亮暗端；图例 `t = 0.5 · Vectors · Cool to Warm`。标量场切到 Vectors 会被拒绝并 toast 提示。Vectors 可叠加在 Wireframe/Shape only 之上。
   切换到 Contour/Vectors 会自动关闭 Slice/Clip 与 Plot 并禁用其按钮；Field 之外不参与切片、曲线与探针。
6. **色带预设与标签颜色。** 点 DISPLAY 行 **Palette…**（或左键点图例）打开 **Choose Preset** 对话框：16 个 ParaView 风格预设（Fast、Turbo、Cool to Warm、Cool to Warm (Extended)、Black-Body Radiation、X Ray、Inferno / Viridis (matplotlib)、Black, Blue and White、Blue Orange (divergent)、Cold and Hot、Linear Green (Gr4L)、Rainbow Desaturated、Blue - Green - Orange、Rainbow Uniform、Yellow - Gray - Blue），两列卡片、搜索过滤、**Invert**、底部预览，双击或 **OK** 应用。点 **Labels…**（或右键点图例）选择图例标题/副标题/刻度颜色（默认 `#E8F2FF`）。确认后场色、图例渐变与标签立即更新；未选场时这两个按钮也可用。色带预设、Invert 与标签颜色只在本次会话内跨算例保留，不写入 INI，重启恢复默认。
7. **底部视图条、透视/正交。** 底部横条为 `+X −X +Y −Y +Z −Z | ISO Fit ↺ ↻ | Persp/Ortho | Lock/Locked`（场景宽 ≥ 760、高 ≥ 360 时显示；边界面板打开时自动左移避让，Console 停靠底部时位于其上方）：轴视图清 roll/zoom/pan；ISO 等轴测（yaw −32°、pitch 24°）；Fit 重置缩放/平移/roll；↺/↻ 绕视图轴 ±90°（累加并归一化到 [−180°, 180°]）；**Persp/Ortho** 切换透视（默认，相机 FOV 32°，近大远小）与正交（去掉 z 的平行投影）。切换作用于网格、边界面、Slice/Clip、Contour、Vectors 与探针拾取，ViewCube/坐标轴方向不变。左键拖动旋转、右键/中键平移、滚轮缩放照旧；3D 下可对照 `field_point_3d.png`（透视）与 `field_point_3d_ortho.png`（正交）。
8. **Lock view（锁定视图）。** 点视图条 **Lock**（变 `Locked`）后，鼠标拖拽轨道/平移、滚轮缩放、双击 Fit、±X/±Y/±Z、ISO、Fit、↺/↻ 与 Persp/Ortho 全部禁用（按钮灰显、光标改箭头）；图例改色/标签色与 Plot 探针点击仍可用，改场/时间/显示/Contour/Vectors 不受影响。与 Lock time 独立；新算例/清除算例时两者重置；每场景独立、不写 INI；锁定不阻止 Snapshot 与 Animation。
9. **实时刷新。** Mesh Scene 每 900 ms 检查一次场目录：串行算例列出 `timeRoot` 下各时间目录的文件名，并行算例包含所有 `processor*` 时间目录；签名还包含每个文件的 **size + mtime**，因此原地重写或写了一半后补完的场文件也会触发重载；**隐藏/最小化的场景不轮询**，读失败时清签名、下个 tick 重试。只有字段列表、时间列表或文件状态变化才重载。重载保留当前字段与分量；原先在最新时间则跟随新的 latest，否则保留用户选的时间（Lock time 时始终保留当前时间，除非该时间被删除而回退最新）；不重置相机、Slice/Clip、Contour/Vectors 参数与 Plot。实测在 damBreak（t = 0.5 为 latest）外复制 `0.5`→`0.55`（仅补 `alpha.water`）后约 2.6 s 内 TIME 自动变为 0.55、图例显示 `t = 0.55`；Lock time 下 TIME 保持 0.5、`max is 11`。长算例（如 4 进程 × 500 时间目录）每次轮询仍可能约 0.7–1.1 s；Files 树签名仍只比较路径（日志追加不重建）。
10. **Slice / Clip.** 点工具栏 **Slice** 或 **Clip** 打开数据条第 4 行（仅激活时出现）——**AXIS**（X/Y/Z）、**POS** 滑块（右侧显示实际坐标）、Clip 的 **Invert** 复选框与 **Close**。Slice 只画切割平面上的截面；Clip 保留平面一侧，显示被裁剪的原始边界面 + 切面。两者只适用于 **Field** 表示，按当前场/分量的值着色，遵循 Boundaries 的隐藏设置；平面恰好落在网格面上时只保留一侧，避免重复截面。**Point Data** 下截面/裁剪后的边界面按顶点值做光照插值（图例 `SLICE Z = 0.0073 · Point`；Clip 同样带 `· Point`，勾选 Invert 时追加 `· inverted`）；**Cell Data** 下仍按所属 cell 平涂（v3.6 的行为）。图例随数据条高度动态下移，不与控件重叠。
11. **Plot over Time.** 点工具栏 **Plot**（仅 Field 表示可用）；对话框对当前场/分量的全部时间目录计算 **Min / Mean / Max** 并绘制曲线；在场景中**点击网格**即可放置探针（取最近可见边界面的 owner 单元），曲线追加 **Probe (cell N)**，场景上显示十字与 `probe · cell N` 标签；**Export CSV…** 导出带注释与 `time,Min,Mean,Max,Probe (cell N)` 列的数据。对话框为非模态，可移动/缩放；切到 Contour/Vectors 或改场/分量时自动关闭，关闭后探针清除。Lock view 下仍可点击网格放探针。
12. **Animation…**：点 DISPLAY 行末尾 **Animation…**（无场时禁用；锁定不阻止导出），选择 **Animated GIF**（逐帧延迟默认 250 ms、宽度默认 960 px 不放大、可循环）或 **PNG frame sequence**，指定输出路径后导出全部时间目录。导出时隐藏数据条与边界列表，HUD、图例、视角与工具栏保留在画面内，临时 Plot 探针与 toast 会被排除；有进度与取消；完成后恢复原来的时间与 UI。GIF 由内置 `OFGifWriter` 生成（GIF89a、每帧 256 色中位切分调色板、LZW、NETSCAPE 循环），不依赖 ffmpeg/Pillow；PNG 帧命名为 `<名称>_0001.png …`。导出期间跳过场目录轮询。
13. **并行算例**：`decomposePar` 后以 `mpirun … -parallel` 运行、尚未 `reconstructPar` 的算例可直接打开。工作台自动识别 processor 结果较新/根目录无结果，读取 `processor0…N` 的 `constant/polyMesh` 与时间目录、合并单元/面/边界面（去掉 processor 内部补丁），并拼接各 processor 的场值；HUD/状态栏显示 `parallel ×N`，Simulation 树的 Fields 与 Latest time 跟随 processor 结果。之后若执行 `reconstructPar` 使根目录结果不旧于 processor，则自动回到串行读取。并行算例同样支持多场景、Contour 与 Vectors。

实现方式：`OFFieldReader` 扫描时间目录，读取 ASCII `internalField`（`uniform` 与 `nonuniform List<scalar|vector>`）；`OFMeshReader` 完整读取 `owner`、`neighbour`，使边界面颜色取自相邻单元，并为切片/裁剪提供单元拓扑；`OFCaseSource` 负责串行/并行布局判定；`OFPostGeometry` 从 owner/neighbour 构建“单元→面”、单元包围盒与中心，计算截面/裁剪多边形并记录每个顶点的来源 cell 边（`OFPostSample{a,b,t}`）；`OFSurfaceRaster`（`ofsurfaceraster.*`，仅 QtGui/QtCore、无 OpenGL 的 CPU 软件光栅器，z-buffer + Gouraud）负责 Point Data 边界面、Slice/Clip、Contour 与 Vectors 的三角形光栅化（Point Data 可见面与 Slice/Clip 多边形 ≤ 14,000 时 2x 超采样；Contour 按三角形总数 ≤ 16,000 时 2x）；`OFColorMaps` / `OFColorMapDialog` 提供 16 个色带预设与 Choose Preset；新增 `src/offielddisplay.*`（`ofIsoSurfaces()` 做单元级四面体分解与 marching tetrahedra；`ofGlyphCells()` 空间分箱选点；`ofVectorGlyphs()` 生成箭头几何）；`OFGifWriter` 负责动画编码。场激活时 `viewOrigin()` / `viewAutoFit()` 把网格取景到数据条与视图条之间的可用画布，Console 停靠时自动缩小；`projectCameraPoint()` 在透视（FOV 32°，`distance − z`）与正交（去 z）之间切换。对于 2D 网格，empty 的前/后补丁覆盖整个计算域，因此边界场视图与 ParaView 默认的 2D 表面视图一致。二进制网格/场仍会被跳过（场提示用 `foamFormatConvert -ascii` 转换）。**尚不提供**流线、体渲染、任意方向平面、多平面组合或 `boundaryField` 取样：Slice/Clip 仅支持轴对齐平面；Contour 是单元级四面体化等值面（有棱面/阶梯感，不是自适应平滑等值面），iso 等于全局 min/max 时为空；半透明 Contour/Vectors 用 z-buffer 不排序（重叠处可能不混合）；Vectors 仅用于向量场，长度按 `sqrt(|U|/max)` 压缩、底图变暗 40% 是刻意的可读性设计；Point Data 的顶点值是**近似**（不读取 OpenFOAM 的 `boundaryField` 或插值库；并行算例不合并 processor 界面两侧顶点）；图例/Plot/导出的 Min/Max 始终来自 cell 值。

*以下 `field_view`、`field_parallel`、`field_slice`、`field_clip`、`plot_over_time`、`field_animation_frame` 等图拍摄于 v3.6/v3.7（旧版布局），保留用于说明并行读取、Slice/Clip、Plot 与动画导出功能；v3.8 当前外框与数据条见页面顶部主图及下方 3.8 截图。*

![物理场可视化](docs/images/field_view.png)

*`examples/damBreak` 在 t = 0.5 s 的 `alpha.water` 分布；色带使用 Cool to Warm 并按真实数据范围标注。*

![并行算例的合并场](docs/images/field_parallel.png)

*4 进程运行的 `damBreak-parallel`（`decomposePar` + `mpirun -np 4 interFoam -parallel`，无根目录结果）：`alpha.water` 由 4 个 processor 的场拼接后显示；HUD/状态栏显示 `parallel ×4`，状态栏为合并后的 2,268 cells · 9,266 faces · 5 patches。*

![3D Slice](docs/images/field_slice.png)

*3D `cavity3D`（1,000 cells，6 个时间目录）的 `U` 模长在 `SLICE Z = 0.05` 处的截面；图例副标题显示切片位置，截面按单元着色并带轻微光照。*

![3D Clip](docs/images/field_clip.png)

*同一 3D 算例的 `CLIP X = 0.05`：只保留 X ≤ 0.05 的一侧，显示被平面裁剪后的壁面与切面；勾选 **Invert** 可改为保留另一侧（下图）。*

![3D Clip Invert](docs/images/field_clip_invert.png)

*`CLIP X = 0.05 · inverted`：保留 X ≥ 0.05 的一侧；切面位于左侧，图例标题追加 `inverted`。*

![Point Data 下的 Slice](docs/images/field_point_slice.png)

*2D `damBreak`（t = 0.5）在 **Point Data** 下的 Slice Z：切面按顶点值插值并保留光照，图例副标题 `t = 0.5 · SLICE Z = 0.0073 · Point`；数据条同时显示 **DATA: Point Data** 与 SLICE 工具行。*

![3D Point Data](docs/images/field_point_3d.png)

*3D `cavity3D`（1,000 cells）的 `U` 模长在 t = 0.1 的 **Point Data** 视图（ISO，含底部视图条）：顶点插值让 3D 边界面上的场平滑过渡，图例副标题 `t = 0.1 · Point Data · Cool to Warm`。*

![3D Point Data Slice](docs/images/field_point_3d_slice.png)

*同一 3D 算例的 `SLICE Z = 0.05`（Point Data）：截面在单元边两端的顶点值之间插值（图例 `t = 0.1 · SLICE Z = 0.05 · Point`），光照与 Cell Data 一致。*

![3D Point Data Clip](docs/images/field_point_3d_clip.png)

*`CLIP X = 0.05`（Point Data）：保留 X ≤ 0.05 一侧，被裁剪的原始壁面与切面按顶点值插值；勾选 **Invert** 后保留 X ≥ 0.05 一侧，图例变为 `CLIP X = 0.05 · Point · inverted`（[图](docs/images/field_point_3d_clip_inverted.png)）。*

![3D 正交投影](docs/images/field_point_3d_ortho.png)

*同一 3D `cavity3D` 算例的 `U` 模长（Point Data）切到 **Ortho**（正交投影）：底部视图条按钮显示 `Ortho`，立方体各棱平行、无近大远小；对照上方 `Persp`（透视，FOV 32°）的 `field_point_3d.png`。*

![3D Contour 等值面](docs/images/mesh_scene_contour_3d.png)

*3D `cavity3D` 的 `U` 模长在 t = 0.1 的 **Contour** 表示（LEVELS = 4，OPACITY = 100%）：4 级等值面按各自 iso 值着色（图例 `t = 0.1 · Contour ×4 · Cool to Warm`）；单元级四面体化会带棱面/阶梯感，不是平滑等值面。*

![3D Vectors 矢量云图](docs/images/mesh_scene_vectors_3d.png)

*同一 3D 算例的 `U` 在 **Vectors** 表示（DENSITY = 5、SCALE = 3.0×、OPACITY = 100%，图例 `t = 0.1 · Vectors · Cool to Warm`）：箭头按单元中心与局部速度方向绘制，底图压暗到 40%，可清楚看到顶盖驱动造成的环流。*


![Plot over Time](docs/images/plot_over_time.png)

*`cavity3D` 的 `U` 模长 Plot over Time：6 个时间点的 Min / Mean / Max 曲线，以及点击顶部红色单元后加入的 `Probe (cell 61)` 曲线；底部 **Export CSV…** 写出同样的数据。*

![Plot over Time 探针](docs/images/plot_probe_marker.png)

*点击网格放置探针后，场景显示十字准星与 `probe · cell 61` 标签；底部 toast 提示已加入曲线。*

![GIF 动画帧](docs/images/field_animation_frame.png)

*`Animation…` 导出的 GIF 中间帧（960×558，250 ms/帧，循环）：`damBreak-parallel` 的 `alpha.water` 在 t = 0.05；导出帧只保留场景、HUD、图例与工具栏，不包含场工具条/边界列表。*

### 6. 多个 Mesh Scene、Contour/Vectors 与锁定

**多个 Mesh Scene。** 标签栏右上角 **+**、`Ctrl+Shift+N`、VIEW → Scenes → **New Mesh Scene**、命令面板或场景标签右键都可在当前算例上新建场景（默认 `Mesh Scene`、`Mesh Scene 2`…）。`F2`、双击场景标签或右键 **Rename Scene…** 改名（对话框标题 `Rename Mesh Scene`，提示 `Mesh Scene name:`；trim、非空、≤60 字符，取消不改）。每个场景独立保存字段、时间、Point/Cell、色带、表示与参数、相机、Slice/Clip、锁定状态、边界可见性与颜色；新场景加载当前算例但默认 `None — patch colours`，不会复制其他场景的场与相机。场景标签始终排在编辑器标签之前；多于一个场景时标签右侧出现关闭按钮（最后一个不可关闭），关闭当前场景优先切左邻、否则右邻；关闭算例清空所有场景但保留标签。场景名与列表只在本次会话内有效（不写 INI），重启回到单个 `Mesh Scene`。打开/刷新/运行结束会把当前算例同步到所有场景，大网格或多场景时载入会变慢。**场景之间没有锁定联动**：每个场景的 Lock time / Lock view 各自独立。

**Contour 与 Vectors。** 选中场后在 **DISPLAY** 行选择表示：

- **Contour**：调整 `LEVELS`（1–10，默认 4）；`LEVELS=1` 时用 `ISO` 滑块选单个等值；`OPACITY` 调透明度。等值线/等值面按各自 iso 值的色带颜色着色，图例显示 `Contour ×N`；Contour 始终使用 Point Data 顶点插值（DATA 禁用）。
- **Vectors**：需要向量场（如 `U`）；`DENSITY` 1–10、`SCALE` 0.2×–5.0×、`OPACITY`。箭头长度按 `sqrt(|U|/max)` 压缩、底图压暗到 40%；标量场会被拒绝并提示。Vectors 可叠加在 Wireframe / Shape only 上。

两者都会自动关闭 Slice/Clip/Plot（按钮禁用）；切回 **Field** 即可使用切片、曲线与探针。

**锁定与投影。** 时间条 **Lock time** 冻结当前时间（按钮变 `Time locked`）；视图条 **Lock** 冻结视图（变 `Locked`，拖拽/缩放/轴视图/Persp/Ortho 全部禁用）。两者独立、每场景独立、不写 INI、新建或清除算例时重置，且不阻止 Snapshot/Animation。视图条 **Persp/Ortho** 切换透视（默认，FOV 32°）与正交；`Lock view` 打开时该切换也被禁用。

**安静刷新与锁定。** 非网格类求解/后处理成功结束时，各场景只重读场目录与当前场数值，相机、Lock time/Lock view、Field/Contour/Vectors、Slice/Clip、隐藏边界与边界颜色保持不变；以网格步骤为末步的工作流、F5、失败或停止仍全量重载并重置视图。

**旧布局图注。** `docs/images/` 中仍保留 `mesh_workspace.png`、`field_view.png`、`field_slice.png`、`field_clip*.png`、`plot_over_time.png`、`field_animation_frame.png`、`run_workflow.png` 等 v3.5/3.6 截图，仅用于说明功能，不代表 v3.8 当前外框；当前外框见顶部主图与 `mesh_scene_*.png`、`console_dock.png`。

---

## OpenFOAM v2606 适配

界面与命令目录针对随附源码 `OpenFOAM-v2606`（ESI / OpenCFD）核对：

- 该发行版提供经典求解器可执行文件：`icoFoam`、`pisoFoam`、`pimpleFoam`、`simpleFoam`、`nonNewtonianIcoFoam`、`rhoSimpleFoam`、`rhoPimpleFoam`、`rhoCentralFoam`、`interFoam`、`interIsoFoam`、`multiphaseInterFoam`、`buoyantSimpleFoam`、`buoyantPimpleFoam`、`chtMultiRegionFoam`、`scalarTransportFoam`、`potentialFoam` 等；
- **不包含 `foamRun`**（该名称属于其他发行版/版本的模块化入口），因此未列入目录；
- 命令目录包含 `blockMesh`、`snappyHexMesh -overwrite`、`checkMesh`、`renumberMesh -overwrite`、`decomposePar`、`reconstructPar`、`surfaceFeatureExtract`、`topoSet`、`setFields`、`createPatch -overwrite`、`postProcess -latestTime`、`foamToVTK -latestTime`、`paraFoam`；
- 并行命令为 `mpirun -np <N> <solver> -parallel`，`decomposeParDict` 由 Run Setup 更新 `numberOfSubdomains`（必要时补 `method scotch`）；
- 修改 `controlDict` 仅通过用户显式点击 **Apply to dictionaries** 发生，并先经过数值校验；不会在后台悄悄改写算例。

### 模板与示例

| 路径 | 说明 |
|------|------|
| `src/templates/cavity/` | 来自 v2606 `tutorials/incompressible/icoFoam/cavity/cavity` 的 20×20×1 icoFoam 瞬态层流算例（仅 `decomposeParDict` 调整为 4 子域，便于并行 UI） |
| `src/templates/channel/` | simpleFoam 稳态层流平面通道，24×12×1，含 laminar 的 `turbulenceProperties`；按 v2606 语法编写，静态校验通过，尚未用真实求解器跑过 |
| `src/templates/blank/` | 可编辑的最小 icoFoam 起步骨架，带 TODO 注释 |
| `examples/lidDrivenCavity/` | cavity 模板 + 预生成 ASCII polyMesh + `.foam` 文件：points 882、cells 400、faces 1,640（内部面 760；movingWall 20 / fixedWalls 60 / frontAndBack 800） |
| `examples/damBreak/` | 基于 v2606 `tutorials/multiphase/interFoam/RAS/damBreak/damBreak` 的演示算例；在 WSL 用 OpenFOAM v2206 执行 `blockMesh → setFields → interFoam` 至 t = 0.5 s（writeInterval 0.05，ASCII），含 0、0.05 … 0.5 与日志，用于场显示、播放、Slice/Clip、Plot 与动画演示 |

模板通过 Qt 资源嵌入应用，`New Case` 会在本机创建可编辑的算例目录；`release/examples/` 随包提供示例。静态校验：

```powershell
python tools/validate_case_templates.py
python tools/generate_polymesh.py --check-only --out examples/lidDrivenCavity
```

---

## 快捷操作

| 快捷键 | 操作 |
|--------|------|
| `Ctrl+N` / `Ctrl+O` | 新建案例 / 打开案例 |
| `Ctrl+S` / `Ctrl+Shift+S` | 保存当前标签 / 保存全部已修改文件 |
| `Ctrl+W` / `Ctrl+Shift+W` | 关闭当前编辑器标签（场景标签激活且场景 >1 时关闭当前场景）/ 关闭案例 |
| `Ctrl+K` 或 `Ctrl+Shift+P` | 命令面板 |
| `Ctrl+Shift+N` | 新建 Mesh Scene |
| `F2` | 重命名当前 Mesh Scene（场景标签激活时） |
| **Ctrl+\`** | 显示/隐藏 Console（停靠面板或浮窗） |
| `F5` | 刷新案例（网格、字典、运行设置） |
| `F6` / `Shift+F6` | 运行求解器 / 停止当前命令 |
| `Ctrl+Shift+W` | 关闭当前案例（有未保存编辑时会询问） |
| 场景内：左键拖动 / 滚轮 / 右键或中键拖动 / 双击 | 旋转 / 缩放 / 平移 / 适配视图（Lock view 时全部禁用） |
| 场景底部视图条：`+X −X +Y −Y +Z −Z` / `ISO` / `Fit` / `↺` `↻` / `Persp` `Ortho` / `Lock` `Locked` | 轴视图 / 等轴测 / 适配 / 绕视图轴 ±90° roll / 透视或正交投影 / 锁定或解锁视图 |
| 场景标签：双击 / 右键 / 关闭按钮 × | 重命名 / 菜单（Rename Scene…、New Mesh Scene、Fit view、Save scene snapshot…、Close Scene）/ 关闭当前场景（>1 时） |
| 时间条：首 / 上一个 / 播放暂停 / 下一个 / 末、帧索引、`Lock time` | 跳到首/末、单步、450 ms 循环播放、直接输入 0-based 帧号、冻结当前时间 |
| Console：拖动标题栏 / 双击标题栏 / 标题栏 × | 停靠到左/右/上/下或拖出成浮窗 / 浮动或回停 / 关闭（状态栏按钮同步）；底部停靠时只占中央工作区下方 |
| Boundaries：点击色点 / **Reset** | 修改该 patch 的边界颜色 / 恢复默认颜色 |
| 控制台：`Tab` / `Shift+Tab` / `↑` `↓` / `Enter` / `Esc` | 补全或循环候选 / 运行当前候选 / 关闭候选列表 |
| 编辑器：`Tab` / `Enter` / `空格`（弹窗打开时）/ `Ctrl+Space` / `Esc` | 接受建议 / 按需显示建议 / 关闭弹窗 |
| 编辑器：关键词后按 `空格` | 弹出该文件、该关键词的可选设置（`writeControl `、`type `、`solver `…） |
| Mesh Scene：`DISPLAY` / `DATA` / `Palette…` / `Labels…` / `Slice` / `Clip` / `Plot` / `Animation…` / 播放 `▶` | Field·Contour·Vectors / Point 或 Cell Data / 色带预设 / 图例标签颜色 / 平面切割 / 裁剪 / 时间曲线 / 导出 GIF 或 PNG 序列 / 播放时间目录；Contour 的 `LEVELS` `ISO` `OPACITY`、Vectors 的 `DENSITY` `SCALE` `OPACITY` 在 DISPLAY 行 |

文件标签右键可 Close、Close Others、Close All、Copy Path、Show in Explorer；Files 树右键可 Open、Show in Explorer、Copy Path、Refresh。

交互补充：点击 Console 任意位置即可直接输入（Shift+拖动选择日志）；Console 标题栏可拖动停靠/浮动，双击浮动/回停，底部停靠时只占中央工作区下方。点击 Boundaries 行内除色点外任意位置切换该边界，点色点改边界颜色，**Reset** 恢复默认；Files 树中选中文件按 **Enter** 打开。Mesh Scene 的 **FIELD / COMP / DATA** 选择场、分量与 Point/Cell Data，TIME 行步进/跳帧/输入帧号与 **Lock time**，**DISPLAY** 选择 Field/Contour/Vectors 并调 `LEVELS`/`ISO`/`OPACITY` 或 `DENSITY`/`SCALE`/`OPACITY`，**Palette… / Labels…** 或点击/右键图例改色带与标签颜色，**Slice / Clip / Plot** 仅用于 Field，**Animation…** 导出动画；底部视图条切轴视图、ISO、Fit、roll、**Persp/Ortho** 与 **Lock/Locked**。场景标签可用 **+** / `Ctrl+Shift+N` 新建、`F2`/双击重命名、右键菜单或 × 关闭（>1 时），每个场景独立保存显示状态。

更多细节见 [docs/workbench.md](docs/workbench.md) 与 [docs/verification.md](docs/verification.md)。

---

## 从源码构建

环境：Qt 6.10.3（MinGW 64-bit）、MinGW-w64 GCC 13+、C++17；模块 Core/Gui/Widgets/Svg/SvgWidgets。

```powershell
# Windows / PowerShell（按本机 Qt 与 MinGW 路径调整）
$env:PATH = "D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;$env:PATH"
Set-Location OpenFOAMGUI
qmake OpenFOAMGUI.pro -spec win32-g++ CONFIG+=release
mingw32-make -f Makefile.Release -j4
# 输出：release\OpenFOAMworkbench.exe（TARGET = OpenFOAMworkbench）
```

v3.0 最终 release（由 3.9.0 重编号；功能与审计内容不变）：`release/OpenFOAMworkbench.exe` **2,659,328 字节**（2027-01-02 00:28:17，FileVersion/ProductVersion **3.0.0.0**，SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12`）；全量 clean 构建 **83.4 s**、**0 errors / 0 warnings**、**54 个 `object_script` 条目 / 55 个对象（36 源码 + 17 moc + qrc_resources + Win32 resource）**，`windeployqt` exit 0。此构建取代此前的 3.9.0 构建；qmake 生成 `OpenFOAMworkbench_resource.rc`（3.0.0.0）。Windows 安装包构建见 [docs/build.md](docs/build.md)（Inno Setup 6.7.1，`packaging/OpenFOAMworkbench/`）。v3.0 测试：`field_display_check` **317/317**、`surface_raster_check` **236 checks / 0 failures**、`runtime_worker_check` bench **13/13**（echo 17 / pwd 17 / ls 23 ms，ready 15.4 s）与 functional **122/122**；静态校验全过（IntelliSense 重生成 SHA-256 仍为 `F34B8F62…D9CB`，949,689 字节）。截图未重拍，界面外观与 v3.8.x 相同（旧截图状态栏显示旧版本文字）。

```bash
# Linux（代码包含本地 bash 运行后端；本机未做 Linux 编译验证）
qmake6 OpenFOAMGUI.pro CONFIG+=release
make -f Makefile.Release -j$(nproc)
```

`OpenFOAMGUI.pro` 定义 `OFWB_SOURCE_DIR` 供开发态定位 `examples/lidDrivenCavity`。若移动 exe，请把 `examples/` 放在其旁边（`release/` 已附带）。`OFWB_SOURCE_DIR` 不参与求解，只在查找示例时作为候选路径。

旧版界面源码、资源与数据已全部从项目和构建中移除。`src/` 仅保留新工作台（`workbench*.cpp`、`wb*.cpp`）与共享核心：代码编辑器、polyMesh 读取、边界同步工具。

### 测试工具

- `tools/validate_case_templates.py`：模板与示例静态校验；
- `tools/generate_polymesh.py`：生成/校验 cavity 的结构化 ASCII polyMesh；
- `tools/generate_openfoam_intellisense.py`：从随附 `vscode-openfoam` 的关键词索引与补全引擎重建 `src/data/openfoam_intellisense.json`（59 个文件键、713 个共享词 + 59 个文件 1,040 个关键词的设置值表 12,475 候选 / 全局 542 关键词 3,875 候选；约 949,689 字节，确定性可复现）；
- `tests/validate_intellisense_settings.py`：校验设置值结构、候选命中、detail 与跨文件回退规则；
- `tests/mock-openfoam/`：**仅用于 UI 测试的 WSL mock 运行时**（明确输出 mock 标识，不写假结果；blockMesh 仅识别 20×20×1 cavity seed）；
- `tests/ui_preview/`：离屏渲染命令面板的预览工具（文档截图用）。
- `tests/icon_preview/`：将 `src/icons/openfoam-workbench.svg` 渲染为各尺寸 PNG（用于 `.ico` 与文档）；
- `tests/editor_preview/`：离屏渲染编辑器补全卡片与关键词设置卡片的预览工具（可传入 `write`、`writeControl `、`type fixed` 等键入片段，用于检查/文档截图）；
- `tests/gif_writer_check/`：`OFGifWriter` 的独立测试工程与 Pillow 校验脚本（帧数/时长/循环/像素误差）；
- `tests/plot_preview/`：`OFPlotDialog` 的离屏预览与 42 项自测（曲线、CSV、关闭/更新探针）；
- `tests/colormap_preview/`：16 个色带预设与 **Choose Preset** 对话框的离屏预览/自测（`selftest.log` 194 项通过，`screenshots/` 9 张 + `swatches/` 17 张）；
- `tests/surface_raster_check/`：`OFSurfaceRaster` 软件光栅器自测（`selftest.log` 236 项通过，`images/` 20 张；含 1080p 40k 三角形基准）；
- `tests/runtime_worker_check/`：持久化命令 worker、legacy 回退、停止与析构清理的 QCoreApplication 测试与基准（`main.cpp`、`runtime_worker_check.pro`、`runtime_legacy_check.pro`、`README.md`、`legacy/` 冻结旧实现、`results/` 日志；worker 122 PASS、强制 legacy 88 PASS；v3.0 bench 13/13，echo 17 / pwd 17 / ls 23 ms，ready 15.4 s；构建目录已清理，运行时会自建 `build/` 与 `build-legacy/`）；
- `tests/field_display_check/`：Contour/Vectors 几何模块（`offielddisplay.*`）的独立自测、性能基准与离屏预览（`selftest.log` **317 checks / 0 failed**；`images/` 3 张预览；damBreak 2,268 cells 上 5 级等值面 5.88 ms、Glyph 399 箭头/9,576 tris 3.90 ms、`ofGlyphCells` 0.17 ms）；
- `tools/make_app_icon.py`：将渲染好的 PNG 打包为 `src/bychen.ico` 与文档预览图（需要 Pillow）。

---

## 项目结构

```
OpenFOAMGUI/
├── src/
│   ├── main.cpp                     # 启动 OpenFOAM Workbench（支持 --case <dir>）
│   ├── workbenchwindow.*            # 工作台外壳：QMainWindow；顶部全宽 Ribbon（setMenuWidget）、左侧 Workspace Dock、中央场景/编辑器标签、多 Mesh Scene 管理、可停靠 Console、固定窗口标题 OpenFOAM Workbench
│   ├── workbenchcommands.cpp        # 命令分发、案例/运行时对话框、命令面板与树操作
│   ├── workbenchinspector.cpp       # 上下文属性页内容
│   ├── workbenchrun.cpp             # Run Setup 写回、求解/工作流队列、停止、进度
│   ├── wbtheme.*                    # 配色、图标、全局 QSS
│   ├── wbribbon.*                   # 可折叠功能区：标签栏 + 按需展开的命令区
│   ├── wbsimulationtree.*           # Workspace Dock：Simulation / Files / Runtime / Setup / Properties；Files 树懒加载、筛选全载/清除恢复展开、同算例跳过重建，仅 Files 页可见时轮询（500/1500 ms）
│   ├── wbmeshscene.*                # Mesh Scene：分组工具条、DATA/TIME/DISPLAY 数据条、Field/Contour/Vectors、Slice/Clip/Plot、时间与视图锁定、透视/正交、自适应取景、视图条、场目录 900 ms 刷新（size+mtime 签名）、按场景复用光栅缓冲
│   ├── offfieldreader.*             # ASCII 场发现与 uniform/nonuniform internalField 读取（并行 processor 拼接）
│   ├── ofcasesource.*               # 串行 / 并行 processor0…N 数据源判定与时间目录
│   ├── ofpostgeom.*                 # 单元拓扑缓存、Slice 截面与 Clip 几何
│   ├── ofgifwriter.*                # 内置 GIF89a 动画编码器（中位切分调色板、LZW、循环）
│   ├── ofplotdialog.*               # Plot over Time 自绘曲线对话框、探针序列与 CSV 导出
│   ├── ofcolormap.*                 # 16 个 ParaView 风格色带预设（OFColorMaps）
│   ├── ofcolormapdialog.*           # Choose Preset 对话框（搜索、Invert、预览）
│   ├── ofsurfaceraster.*            # CPU 软件三角形光栅器（Gouraud、z-buffer、2x 超采样；无 OpenGL）
│   ├── offielddisplay.*             # Contour（marching tetrahedra 等值面）与 Vectors（箭头几何、空间分箱）几何模块
│   ├── wbcase.*                     # 案例扫描、owner/patch/场解析、受控字典写回
│   ├── wbruntime.*                  # WSL/本地 bash 执行、自动发现、探测、持久化命令 worker 与 legacy 回退；Stop 经 worker stdin（OFWB_STOP/OFWB_KILL）
│   ├── wbruntimepanel.*             # 左侧 Runtime 标签：后台自动探测、Test & apply、状态卡
│   ├── wbcatalog.*                  # v2606 命令与求解器目录、流水线生成
│   ├── wbrunpanel.*                 # Run Setup 页（承载于 Workspace Dock）
│   ├── wbinspector.*                # Properties 页（承载于 Workspace Dock）
│   ├── wbconsole.*                  # 输出与命令控制台（大输出 16 ms/1000 行批量合并，只读日志去 undo）
│   ├── wbcommandref.*               # 可搜索命令目录（工具、求解器、辅助函数、Shell）
│   ├── wbcommandreferencedialog.*   # OpenFOAM Command Reference 对话框
│   ├── wbnewcasedialog.*            # New Case 模板对话框
│   ├── wbcommandpalette.*           # Ctrl+K 命令面板
│   ├── ofintellisense.*             # 按字典 + 共享的 OpenFOAM 词库，以及关键词→设置值查询
│   ├── data/openfoam_intellisense.json  # 由 vscode-openfoam 索引与补全引擎生成（949,689 字节）
│   ├── templates/                   # v2606 模板（cavity/channel/blank）
│   ├── icons/                       # 标签关闭、chevron、openfoam-workbench.svg 等 SVG 资源
│   ├── codeeditor.* / ofhighlighter.* / languagedetector.* / linenumberarea.*  # 内置代码编辑器
│   ├── ofmeshreader.*               # ASCII polyMesh 读取（三维场景）
│   ├── syncboundaries.*             # blockMeshDict → 0/ 场文件补丁同步
│   └── bychen.ico                   # 应用图标
├── examples/lidDrivenCavity/        # 带 polyMesh 的演示算例
├── examples/damBreak/               # damBreak 教程副本 + 真实 0…0.5 s 场结果（v2206 运行）
├── tests/mock-openfoam/             # mock 测试运行时
├── tests/ui_preview/                # 命令面板离屏预览
├── tests/icon_preview/              # SVG → PNG 图标渲染
├── tests/editor_preview/            # 编辑器补全 / 关键词设置卡片离屏预览
├── tests/gif_writer_check/          # GIF 编码器独立测试与 Pillow 校验
├── tests/plot_preview/              # Plot over Time 预览与自测
├── tests/colormap_preview/          # 色带预设与 Choose Preset 预览/自测（194 checks、`screenshots/` 9 张 + `swatches/` 17 张）
├── tests/surface_raster_check/      # 软件光栅器自测（236 checks、20 张图、40k 三角形基准）
├── tests/runtime_worker_check/      # 持久化 worker/legacy 测试与基准（README、results/、legacy/）
├── tests/field_display_check/       # Contour/Vectors 几何自测、基准与预览（317 checks、images/ 3 张）
├── tools/                           # 网格生成、模板校验与词库生成脚本
├── packaging/OpenFOAMworkbench/     # Windows 安装包（Inno Setup 6.7.1；脚本/暂存/输出，.gitignore 忽略）
└── docs/images/                     # README 截图（3.8 发布版新拍 15 张；旧 3.5/3.6 图保留作功能参考）
```

---

## 旧版界面移除说明

v3.2 / v3.3 / v3.4 / v3.5 / v3.6 / v3.7 / v3.8 继续保持 v3.1 的彻底清理，而非隐藏入口：

- 删除旧主窗口（v2.0.5 界面）、Classic IDE 菜单与代码路径；
- 删除旧算例浏览器、文件查看器、BC Studio、湍流模型、fvSchemes/fvSolution、snappyHexMesh、字典向导面板及其 JSON 数据资源；
- 删除 Physics/Regions 页与属性面板中所有跳到旧向导的按钮；改为直接在新工作台的代码编辑器中编辑对应字典与场文件；
- 旧版附带的 Y+ / 湍流计算器、Run Python、Run C++ 与暗色主题随旧界面一并移除；
- 构建中不再编译或链接任何旧界面对象，运行时不存在 Classic IDE 窗口或隐藏回退。

旧版中仍有价值的底层能力（多标签代码编辑器、OpenFOAM 语法高亮与补全、ASCII polyMesh 读取、边界名称同步）已保留并仅由新工作台调用。

---

## 已知限制

- 真实端到端执行是在 WSL 的 OpenFOAM v2206 上验证的；本机没有 v2606 可执行文件（只有 v2606 源码）。命令目录针对 v2606；如需使用该发行版，请在 WSL 中安装 v2606。自 v3.2 起优先查找 v2606 路径，也接受其他带经典求解器的已安装 OpenFOAM。
- 编辑器补全是词库/知识库式建议（来自 v2606 教程与源码的逐文件键/值，以及 vscode-openfoam 补全引擎的关键词设置候选），不是语义类型检查，不会验证边界条件组合或算例是否可解；数值型键（`endTime`、`deltaT`、`tolerance` 等）不提供候选；`fvSchemes` 的 `default` 候选跨 ddt/grad/div/laplacian/interpolation/snGrad 各块聚合，靠右侧类型名区分。
- 边界列表只影响预览渲染：隐藏 patch 不会改动 `polyMesh` 或场文件；尺寸行显示无单位的包围盒域尺寸与体积，不是单元尺寸或带物理单位的数值。改边界颜色只影响预览；override 在切换场与 F5 重载网格后保留，新建/重新打开算例（含运行后刷新）时清空；**Reset** 恢复默认色。
- Console 停靠位置/浮窗几何写入用户 INI 并在下次启动恢复（仍保持隐藏）；浮窗是独立顶层窗口；**Reset layout** 回到底部并隐藏。底部停靠时只占中央工作区下方——Workspace 是固定的左侧停靠面板（占满左侧全高，无标题栏、不可拖动/关闭）；`outerSizes` 只保存 Workspace 宽度（旧的两项值兼容取第一项）。窗口标题栏固定为 `OpenFOAM Workbench`，算例名只在 Ribbon 芯片、场景标签 tooltip 与日志中显示。色带预设、Invert 与图例标签颜色只在当前会话内跨算例保留，不写入 INI，重启恢复 Cool to Warm / `#E8F2FF`；边界颜色 override 也不写入 INI。
- 多个 Mesh Scene：场景列表与自定义名不持久化（重启回到单个 `Mesh Scene`）；每个场景各自持有一份网格/场数据，打开/刷新/运行结束会同步 `setCase` 到所有场景，大网格或多场景时载入/刷新更慢；场景之间没有 Lock time / Lock view 联动；不支持拖拽重排场景标签；运行中可关闭场景（仅视觉，不中止命令）；关闭算例会清空所有场景但保留场景标签；至少保留一个场景（最后一个没有关闭按钮）。
- 非网格安静刷新的范围有限：仅成功结束且最后一步不是 `blockMesh`/`snappyHexMesh`/`renumberMesh` 的求解/后处理（solver 单跑、solver/postProcess/reconstruct 工作流、单项 `checkMesh`）保留显示状态；F5、清理时间目录、Mesh 末步工作流、失败或停止、Console 非白名单命令仍全量重载并重置视图（详见上条）。
- 实时刷新：Files 树签名只比较路径（不看内容、大小或 mtime），日志追加不会触发重建；轮询仅在 Files 页可见且窗口未最小化时运行（切回 Files 立即补齐，切到其他页期间不后台遍历）；小算例 500 ms、大文件树（>700 条目）1500 ms；筛选首次会载入全部未展开目录（大算例可能短暂停顿），清除后恢复筛选前展开状态；安全上限 100,000 条目 / 深度 32（跳过隐藏项与根目录 `processor0`）。场目录轮询为 900 ms，签名包含文件名与每个文件的 **size + mtime**（能检测原地重写与补完的文件），隐藏/最小化场景不轮询，读失败下个 tick 重试；长算例（如 4 进程 × 500 时间目录）每次轮询仍可能约 0.7–1.1 s，`discoverFields` 仍会再 `resolve` 一次，场文件解析基于正则（1M 单元 vector 约 1.2–1.8 s），Plot/探针仍同步读取所有时间。
- WSL 命令由常驻 worker 执行：`warmUp()` 启动 `bash --noprofile --norc` 并 source 一次 bashrc，不运行求解器，应用退出时清理 worker 与子进程。worker 未就绪（冷 WSL、首个命令太早）、启动失败、冷却期、运行中退出或 6 s 内未确认 BEGIN 时自动回退 legacy（每条命令一次 `wsl.exe`）；冷 WSL 下 READY 约 15.9 s（boot 超时 30 s），就绪前的首条命令可能走 legacy；Windows Git Bash 本地 shell 不启用 worker；worker 命令中的 `$$` 是 worker bash 的 PID（`$BASHPID` 才是命令子 shell）；命令结束时同进程组残留的后台子进程会被回收，legacy 路径仍会留下已脱离的后台子进程；v3.0 起 Stop 只向 worker stdin 写 `OFWB_STOP`/`OFWB_KILL`，`stop()` 同步约 0 ms、`stop → finished` 约 10–29 ms；忽略 SIGTERM 时仍宽限 1.5 s 后升级 SIGKILL，pidfile helper 仅作 worker 卡死兜底；legacy 回退路径未改；耗时数据来自本机热态实测。
- 物理场可视化读取 **ASCII** `volScalarField` / `volVectorField` 的 `internalField`；Cell Data 逐 cell 平涂，Point Data 由相邻 cell 值按面出现次数平均出顶点值再在面内插值——这是**近似**（不读取 OpenFOAM 的 `boundaryField` 或插值库；并行算例不合并 processor 界面两侧顶点，界面处可能不连续；无贡献顶点为 NaN，含 NaN 顶点的边界面不绘制，Slice/Clip 则回退到所属 cell 值）；**Wireframe** 仍用 Cell Data 颜色；图例、Plot 与导出的 Min/Max 始终来自 cell 值。Point Data/Contour/Vectors 由 CPU 软件光栅化（Point Data 可见面 ≤ 14,000 时 2x 超采样；Contour 按三角形数 ≤ 16,000 时 2x），极大网格或重度过绘制时比纯 Cell Data 慢，动画导出每帧都会重光栅化。流线、体渲染、任意方向/多平面切割与 `boundaryField` 取样尚未提供；二进制场会被跳过，需用 `foamFormatConvert -ascii` 转换。
- **Contour**：等值面由单元级四面体分解 + marching tetrahedra 得到（`ofIsoSurfaces()`）；3D 等值面带棱面/阶梯感，不是平滑或自适应细分的等值面；iso 等于全局 min/max 时没有三角形（`ISO` 滑块两端为空属预期）；Contour 固定使用 Point Data 顶点平均（DATA 下拉禁用、不读取 `boundaryField`）；`OPACITY` 走 z-buffer，半透明等值面不排序，重叠处可能不混合；`LEVELS=1` 之外没有逐个等值手选；颜色按该 iso 值在色带上的位置（含 Invert）。
- **Vectors**：只支持向量场（`U` 等；标量场会被拒绝并提示）；箭头由 `ofGlyphCells()` 空间分箱选点，目标数 `80+60×DENSITY`（140–680）只是目标，实际数量取决于网格与占用箱（damBreak 默认 379）；箭头长度按 `sqrt(|U|/max|U|)` 压缩而非线性，底图压暗到 40%、暗端提亮（`0.92×c+30`）都是刻意的可读性设计；箭头画在场之上，z-buffer 只排序箭头；半透明不排序。标量场选 Vectors 会被拒绝，Slice/Clip/Plot 会被关闭。
- **时间/视图锁定与投影**：Lock time 冻结当前时间（锁定下新时间目录出现时保持当前时间、`max is` 更新；当前时间被删除时回退最新）；Lock view 禁用鼠标与视图条交互（图例点击与 Plot 探针点击仍可用）；两者每场景独立、不写 INI、新算例/清除算例时重置，且不阻止 Snapshot/Animation；场景间不联动。Persp（默认 FOV 32°）/Ortho 只改变投影，不改变 ViewCube/坐标轴方向；锁定后也不能切换投影。
- **自适应取景**：场激活时用 `viewOrigin()`/`viewAutoFit()` 在数据条与视图条之间取景（2D ≈0.53·min、3D ≈0.66·min、0.94 可用高度、夹在 [0.32, 1.15]），用户滚轮 `m_zoom` 仍为相对倍率；无场视图沿用旧 0.535 高度。Console 停靠使场景变矮时网格自动缩小；极窄窗口（<~900 px）数据条控件可能偏挤。
- 并行读取仅支持 ASCII `polyMesh` 与 ASCII 场；要求选中的每个 `processorN` 在同一时刻都存在该场；processor 内部补丁不绘制；若各 processor 场全为 uniform 则显示为单值，混合 uniform/non-uniform 时按该 processor 的 owner 单元数展开 uniform；二进制/缺失 processor 数据会给出明确错误。判定基于根目录与 processor0 的最新场时间；已有更新的根目录重建结果时优先串行。
- Slice/Clip 的截面由单元边与平面求交得到（凸单元假设）：Cell Data 取所属单元的值；Point Data 按每个顶点的来源 cell 边在顶点值之间插值（`OFPostSample{a,b,t}`），NaN 顶点回退到 cell 值；平面与网格面重合时只保留一侧；Clip 只显示保留侧单元的原始边界面与切面，不显示被切开的单元内部体积。
- Plot over Time 是当前场/分量的快照式统计（每时刻 Min/Mean/Max，统一线性 Y 轴）；探针取点击处最近可见边界面的 owner 单元；打开后修改场/分量会关闭对话框，时间播放不会自动重算曲线；数值以 ASCII 读取精度为准，非验证级后处理。
- 动画导出只包含当前视角与当前场/分量；GIF 每帧 256 色局部调色板、无抖动/透明、按 GIF 10 ms 取整延迟；PNG 序列保留视口大小；不含求解过程中的实时录制；导出期间跳过场目录轮询；导出帧排除临时 Plot 探针与 toast，但按既有行为保留 HUD、图例与工具栏（隐藏场工具条与边界列表）。
- 视图条提供 ±X/±Y/±Z、ISO、Fit、±90° roll、Persp/Ortho 与 Lock/Locked；没有任意滚转角输入、相机保存/书签；场景宽 <760 或高 <360 时隐藏。Lock view 打开时轴视图、ISO、Fit、roll 与投影切换全部禁用；左键拖拽轨道旋转、右键/中键平移与滚轮缩放行为与 v3.7 相同。
- 刷新策略：只读 Console 命令成功时不重载；非网格类求解/后处理成功结束采用安静刷新（保留相机、Lock time/Lock view、Field/Contour/Vectors、Slice/Clip、隐藏边界，重读场目录与当前场）；F5、清理时间目录、以 `blockMesh`/`snappyHexMesh`/`renumberMesh` 为末步的工作流、其他单项命令、非只读 Console、失败或停止仍全量 `setCase` 重载并重置视图。Run Setup 的 workflow 勾选与未应用编辑在 Apply/刷新/运行结束后保留（`dirty` 在打开/关闭算例时清零）。
- v3.0 的 CUA 回归覆盖：版本栏 3.0、只读 Console（`echo`/`foamListTimes`）保留 Contour 与时间、重定向命令全量刷新、Apply 保留 workflow、`icoFoam` + `postProcess` 工作流（约 9.6 s）安静刷新保留 Contour 并跟到 0.5、Files 筛选/清除恢复展开、Enter 展开/折叠目录；未重跑含 `blockMesh` 等网格步骤的完整 Run Workflow 全流程。`workbenchrun` 与文件树没有新增独立单测，主要依据现有测试、基准与 CUA 实机；反向 Clip 在切面恰与网格面重合时的归属仅静态确认、本轮未改。截图未重拍（旧截图状态栏仍显示 v3.8.x 文字，界面外观与 v3.0 相同）；3D 六轴仍只逐个点过 −Y/+Z，曲线/探针在 roll 下的拾取未重测。详见 `docs/verification.md`。
- Windows 安装包：`OpenFOAMworkbench-Setup-3.0.exe` 约 46 MB，**未做代码签名**（SmartScreen 可能提示“未知发布者”），安装向导仅英文（应用内与 HTML 文档有中英文）；不捆绑 OpenFOAM solver，求解仍需 WSL2 + 已安装 OpenFOAM；无自动更新；卸载保留用户 INI（`%APPDATA%\OpenFOAMGUI\`）。程序已更名为 `OpenFOAMworkbench.exe`，但项目文件仍名 `OpenFOAMGUI.pro`、窗口标题仍 `OpenFOAM Workbench`、用户设置目录与 Debian 包/命令（`openfoamgui`、`/usr/bin/openfoamgui`）保持不变；安装包的最终字节数/时间/SHA-256（及 exe 校验和）记录在 `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`。
- 随包 `examples/damBreak` 是在 WSL **OpenFOAM v2206** 上运行的演示算例，不是 v2606 二进制结果，也不是经过验证的参考解。
- 网格场景读取 **ASCII** polyMesh；binary polyMesh 会给出明确提示（可用 `foamFormatConvert` 转换）。
- 预览对超大网格限制边界面绘制数量并显示提示；不作定量后处理渲染。
- 仅实现 OpenFOAM 2606 的经典求解器目录；`foamRun` 不在该发行版中，未提供。
- `channel` 模板为按 v2606 语法原创并静态校验，建议在真实环境首次运行前用 checkMesh / simpleFoam 复核。
- ParaView 通过本机 PATH 查找；未安装时尝试 `paraFoam`（需真实运行时支持 WSLg/显示转发）或提示使用 Write VTK。

---

## 链接

- 在线文档：[openfoamgui.readthedocs.io](https://openfoamgui.readthedocs.io/)
- GitHub：[github.com/byChen47/OpenFOAMGUI](https://github.com/byChen47/OpenFOAMGUI)
- OpenFOAM：[openfoam.com](https://www.openfoam.com/)
- ParaView：[paraview.org/download](https://www.paraview.org/download/)

## 许可

用于 CFD 工作流中的教育与研究用途。OpenFOAM 为其各自权利人的注册商标；本工作台是独立前端，不捆绑求解器。
