# 修改日记 (Change Log)

## 2027-01-02 — v3.0 Windows 安装包与程序重命名 OpenFOAMworkbench（版本由 3.9.0 重编号为 3.0）

> **版本说明：** 当前发布版本为 **3.0**，是按用户要求由先前的 **3.9.0** 重新编号（renumbered from 3.9.0；功能、代码审计与安装包内容相同）。v3.8.1、v3.8.0、v3.7 等更早条目（含 2027-01-01 最初的 v3.0.0 条目）保留其历史版本号与数字；下面 2027-01-01 的审计条目已按当前版本标为 v3.0。

### 版本重编号：3.9.0 → 3.0

- 版本号：`OpenFOAMGUI.pro` `VERSION = 3.0`；qmake 生成的 `OpenFOAMworkbench_resource.rc` 为 `FILEVERSION 3,0,0,0`、FileVersion/ProductVersion **3.0.0.0**（ProductName 仍 `OpenFOAMworkbench`）；`src/main.cpp` `setApplicationVersion("3.0")`；Console 横幅 `OpenFOAM Workbench 3.0  ·  targeting OpenFOAM v2606 (ESI)`、状态栏 `Workbench 3.0  ·  OpenFOAM 2606`、About `OpenFOAM Workbench 3.0`、场景角标 `OPENFOAM v2606  ·  WORKBENCH 3.0`。`build-deb.sh` 输出 `openfoamgui_3.0-1_amd64.deb`；`debian/changelog` 顶部新增 `3.0-1` 条目（renumbered from 3.9.0；历史 3.9.0-1 / 3.8.x 条目保留）；`debian/rules` 不变（仍复制 `release/OpenFOAMworkbench`，安装名 `openfoamgui`）。
- 重编号后的 release：`release/OpenFOAMworkbench.exe` **2,659,328 字节**，2027-01-02 **00:28:17**，FileVersion/ProductVersion **3.0.0.0**，ProductName `OpenFOAMworkbench`，CompanyName `Chen Boyao`，OriginalFilename `OpenFOAMworkbench.exe`，SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12`；全量 clean 构建 **83.4 s**、**0 errors / 0 warnings**，**54 个 `object_script` 条目 / 55 个对象（36 源码 + 17 moc + qrc + resource）**，`windeployqt` exit 0。此前 3.9.0 的构建已由本次 3.0 构建取代。
- 打包同步到 3.0：`OpenFOAMworkbench.iss` 的 `AppVersion=3.0`、`AppVerName=OpenFOAMworkbench 3.0`、`VersionInfoVersion=3.0.0.0`、`VersionInfoTextVersion=3.0`；`build-installer.ps1` 输出 `packaging/OpenFOAMworkbench/output/OpenFOAMworkbench-Setup-3.0.exe` 并写 `SHA256SUMS.txt`；`render-docs.py`、`install-info.txt`、`THIRD-PARTY-NOTICES.txt` 与 packaging README、安装信息页、文档标题/页脚均为 OpenFOAMworkbench 3.0。安装包约 46 MB，最终字节数/时间/SHA 记录在 `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`，文档不写死。

### 程序重命名 OpenFOAMworkbench

- `OpenFOAMGUI.pro` 中 `TARGET = OpenFOAMworkbench`；Windows 资源元数据改为 `QMAKE_TARGET_PRODUCT = OpenFOAMworkbench`、`QMAKE_TARGET_COMPANY = Chen Boyao`、`QMAKE_TARGET_COPYRIGHT = Copyright (C) 2027 Chen Boyao`，Description 仍为 `STAR-CCM+ inspired workbench for OpenFOAM v2606`；qmake 现在生成 `OpenFOAMworkbench_resource.rc`（旧 `OpenFOAMGUI_resource.rc` 删除）。`debian/rules` 源路径改为 `release/OpenFOAMworkbench`（Debian 安装仍为 `/usr/bin/openfoamgui`，包名不变）；`workbenchwindow.cpp` 的示例算例缺失提示改为 `next to the OpenFOAMworkbench executable`。**用户设置不变**：`QSettings` 组织名仍为 `OpenFOAMGUI`（`%APPDATA%\OpenFOAMGUI\OpenFOAM Workbench.ini` 路径不变）；窗口标题仍为 `OpenFOAM Workbench`，状态栏仍为 `Workbench 3.0 · OpenFOAM 2606`。
- 可执行文件：重命名后为 `release/OpenFOAMworkbench.exe`；最终 3.0 构建为 **2,659,328 字节**、2027-01-02 **00:28:17**、FileVersion/ProductVersion **3.0.0.0**、SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12`；clean 构建 **83.4 s**、**0 errors / 0 warnings**，**54 个 `object_script` 条目 / 55 个 .o（36 源码 + 17 moc + qrc_resources + Win32 resource）**，`windeployqt` exit 0。
- 统计更正：此前版本条目写的“56 对象（38 源码 + 18 moc）”有误（误计旧遗留 `moc_wbsettingsdialog.o` 且分类有误）；最终发布构建以 **54 条目 / 55 对象（36+17+qrc+resource）** 为准。3.9.0 时期的构建已被 3.0 构建取代。

### Windows 安装包（Inno Setup 6.7.1）

- 新增 `packaging/OpenFOAMworkbench/`：`OpenFOAMworkbench.iss`、`build-installer.ps1`、`render-docs.py`、`install-info.txt`、`THIRD-PARTY-NOTICES.txt`、`stage/`、`output/`（整个 `packaging/` 已被 `.gitignore` 忽略）。`build-installer.ps1` 可传 `-InnoSetup` / `-Python`，输出 `packaging/OpenFOAMworkbench/output/OpenFOAMworkbench-Setup-3.0.exe`（约 46 MB；最终字节数/时间/SHA-256 记录在 `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`，文档不写死）。
- 安装器：`AppName=OpenFOAMworkbench`、`AppVerName=OpenFOAMworkbench 3.0`、Publisher `Chen Boyao`、URLs 取 README Links（GitHub `https://github.com/byChen47/OpenFOAMGUI`、文档 `https://openfoamgui.readthedocs.io/`）、`AppComments` 为 README 简介浓缩版；`InfoBeforeFile` 为基于 README Quick start / Requirements / License 的 `install-info.txt`；图标 `src/bychen.ico`；`WizardStyle=modern dynamic`；`PrivilegesRequired=admin` + `PrivilegesRequiredOverridesAllowed=dialog commandline`（默认全机 Program Files，可选仅当前用户）；`ArchitecturesAllowed=x64compatible`、`MinVersion=10.0.17763`（64 位 Win10 1809+/Win11）；LZMA2/max + Solid。
- 安装内容：`OpenFOAMworkbench.exe`、Qt6 运行时/插件（platforms、styles、imageformats、iconengines、generic、networkinformation、tls、translations、D3Dcompiler/opengl32sw/MinGW 运行库、`qt.conf`）、`examples/`（lidDrivenCavity、damBreak）、由 `README.md` 渲染的 `README.html`（`AppReadmeFile` + `isreadme`）、由 `README_CN.md` 渲染的 `README_CN.html`、原始 `README.md`/`README_CN.md`/`CHANGELOG.md`、`INSTALL.txt`、`THIRD-PARTY-NOTICES.txt` 以及完整 `docs/`（含截图，使 HTML 内 `docs/images/...` 可显示）。
- 开始菜单文件夹 `OpenFOAMworkbench`：OpenFOAMworkbench、Documentation (English)、Documentation (Chinese)、Installation Notes、Sample Cases、Uninstall OpenFOAMworkbench；桌面快捷方式可选（默认勾选）；完成页可勾选启动程序。
- 实机测试（静默 `/CURRENTUSER`，安装/卸载流程）：安装到 `%LOCALAPPDATA%\Programs\OpenFOAMworkbench`；`README.html` / `README_CN.html` 由当前 README 渲染（含首图与 Quick start）；示例/插件/DLL 齐全；HKCU Uninstall 项（DisplayName `OpenFOAMworkbench 3.0`、Publisher `Chen Boyao`、DisplayIcon/UninstallString）正确；6 个开始菜单快捷方式 + 桌面快捷方式创建；已安装 exe 经 CUA 启动成功（欢迎页、状态栏版本 3.0）；卸载 exit 0 后安装目录、快捷方式与卸载注册表项全部清除，用户 INI 保留。首次启动无 `startupCase`，显示欢迎页（No case open）；示例可在 `{app}\examples` 找到。3.0 安装包最终字节数/时间/SHA-256（及 exe 校验和）记录在 `packaging/OpenFOAMworkbench/output/SHA256SUMS.txt`。
- 限制：安装器**未做代码签名**（SmartScreen 可能提示未知发布者）；安装器 UI 仅英文（Inno 自带无简体中文语言文件），文档有中英文 HTML；**不捆绑 OpenFOAM solver**，运行求解仍需 WSL2 + 已安装 OpenFOAM（README 已说明）；安装包约 46 MB；无自动更新。

### 文档

- `README_CN` / `README` 标题改为 **OpenFOAMworkbench v3.0 · OpenFOAM Workbench 2606**，顶部加版本说明（当前 3.0 由 3.9.0 重编号；更早条目保留历史版本号），新增安装包说明与 §1“安装版/便携版”，构建输出与最终数字改为 `release\OpenFOAMworkbench.exe`（83.4 s、54 条目/55 对象、2,659,328 字节、2027-01-02 00:28:17、3.0.0.0、SHA-256 `8F3CBAFA…1C12`），安装包名改为 `OpenFOAMworkbench-Setup-3.0.exe`；`docs/build.md` 新增 **Windows installer (Inno Setup)** 小节并更新构建目标/对象数/debian 说明，验证小节改为 v3.0；`docs/index.md` 增安装包与命名说明；`docs/workbench.md` 更新可执行文件路径、安装版说明与“since v3.0”；`docs/changelog.md` 增英文条目并统一为 3.0。截图未重拍（界面未变，旧截图状态栏仍显示 v3.8.x）。

---

## 2027-01-01 — v3.0 全量代码审计与响应速度/可读性优化（worker Stop 管道、Console 批处理、智能刷新、Files 轮询与光栅缓冲复用；由 3.9.0 重编号）

### Runtime 与 Console 通信

- **Stop 改走现有 worker 管道**：worker 运行命令期间在后台监听 stdin 的 `OFWB_STOP` / `OFWB_KILL`；宿主 `stop()` 只写一行，不再启动 `wsl.exe`/临时脚本，也不阻塞 UI。实测 `stop()` 同步耗时 **171–184 ms → 0 ms**；`stop → finished` **170–194 ms → 10–29 ms**（functional 内 10–32 ms）；SIGTERM 被忽略时仍保留 **1.5 s** 宽限后升级 SIGKILL（1837 → 1512 ms）；pidfile helper 仅作为 worker 卡死时的兜底；legacy 回退路径未改。
- 持久化 worker 命令延迟无回归：最终 bench 中位 `echo 17 / pwd 17 / ls 23 ms`（13/13 PASS；冷 WSL ready 15.4 s；另一次低负载 13 / 14 / 27 ms）。
- **Console 大输出批处理**：`appendRaw` 修复逐行 `remove(0, n)` 的 O(n²)；raw 输出按 16 ms / 最多 1,000 行批量合并，单 cursor + 同色合并 run + 每批一次裁剪/滚动；只读日志关闭 undo，`setProgress` 去重；`appendLog` / `flushRaw` / `plainText` / `clearLog` 先排空 pending；块上限 5,500。离线 offscreen 实测 60k 行 / 4.32 MB 合成求解日志：4 KB 分块 **26.2 s → 6.6 s**；512 B 分块 **22.0 s → 5.7 s**；单大块 `appendRaw` 同步 **11.3 s → 16 ms**（整段渲染约 6.5 s）；349 KB / 4,400 行 **1.20 s → 0.28 s**；11/11 语义检查通过。

### 运行与刷新调用链

- **运行结束不再双重全量刷新**：最后一步的中间刷新取消，只由 `finishRun()` 刷新一次；中间步骤仅在 `scanCase` 结果确实变化时才重建 Simulation 树与场景（`checkMesh` 等无变化步骤不再重读网格/场）。
- **Console 只读命令跳过重载**：`echo/pwd/ls/cat/head/tail/grep/wc/env/printenv/which/type/date/cal/uptime/whoami/id/uname/hostname/ps/df/du/stat/file/realpath/readlink/dirname/basename/true/false/test/sleep/foamListTimes`（可用 `; | &` 组合）成功完成时不触发 `scanCase` / Files / 场景重载；重定向 `>` `<`、`$(`/`${`、反引号、换行、`env <cmd>`、`foamListTimes -rm`、`date -s`、`hostname NAME`、`file -C` 等一律保守排除；非只读 Console 命令与失败/停止保持全量刷新。实机：`echo hello-audit`、`foamListTimes` 后 `p` + Contour + 时间选择保持不变；`echo probe > audit_probe.txt` 后仍完整刷新（Contour 回到 Field）。
- **非网格类求解/后处理“安静刷新”**：成功结束且最后一步不是 `blockMesh` / `snappyHexMesh` / `renumberMesh` 时（solver 单跑、solver/postProcess/reconstruct 工作流、单项 `checkMesh`），场景只重读场目录与当前场数值，**保留相机、Lock time/Lock view、表示（Field/Contour/Vectors）、Slice/Clip 与隐藏边界**；以 `blockMesh` / `snappyHexMesh` / `renumberMesh` 为末步的工作流、其他单项命令、非只读 Console、失败/停止仍全量 `setCase` 重载（F5 与清理时间目录也仍是全量重载）。实机：lidDrivenCavity 上 `icoFoam` + `postProcess` 工作流（约 9.6 s）结束后 `p` 仍为 **Contour**、时间自动到 **0.5**（`max is 5`）、Workflow 勾选保持。
- **Run Setup 保留编辑**：新增 `WbRunPanel::refreshCaseInfo()`，在 Apply / 刷新 / 运行结束后只更新磁盘派生状态（求解器描述、可用状态、预览；仅 `!dirty` 时回读 application/并行/时间），**不再重置 workflow 六个勾选**；`dirty` 在打开/关闭算例时清零（修掉旧 dirty 误弹窗）；先前无网格自动勾选的 Generate mesh 在网格生成后自动取消；Apply 后状态栏显示 `Settings applied. Review the command preview, then start.` 实机：取消 Check mesh、勾选 Post-process → Apply → `touch zzz_panel.txt` 全量刷新后预览仍为 `icoFoam` + `postProcess -latestTime`。
- 逐行 `QRegularExpression` 改为静态预编译；进度解析缓冲区消费改为一次 `remove`；中间步骤用 `sameCaseInfo()` 比较；删除 6 个无生产者命令 ID（`openFvSchemes` / `openFvSolution` / `openTransport` / `openDecompose` / `openTurbulence` / `openSnappy`）；F5 日志改为 `Case refreshed — mesh and case data reloaded.`

### Files 树

- 同算例且 `fileTreeSignature` 未变时 `setCase` **跳过 `rebuildFiles()`**（保留展开/选中/滚动），仍重建 Simulation 树并应用筛选。
- **筛选清除后恢复筛选前展开状态**（不再永久全展开）；按需全载每个筛选会话只做一次；筛选期间切换算例/清空算例会清快照。
- **轮询仅在 Files 页可见且窗口未最小化时运行**（`m_mode != Files || !isVisible() || isMinimized()` 直接返回）；`setMode(Files)` 立即 `refreshFilesIfChanged(false)` 补齐；F5 / 运行结束仍刷新；大树 1500 ms、小树 500 ms 不变。
- 目录签名改为每目录**一次 `AllEntries` 枚举**（再分目录/文件两次遍历，顺序与原签名一致）：真实 1,777 条目教程算例 **约 93–108 ms → 56–66 ms（约 -40%）**；189 条目示例 **6.4–7.1 ms → 3.5–3.9 ms**。
- 目录双击/Enter 切换展开：`setExpandsOnDoubleClick(false)` + 激活槽统一处理，避免 Qt 默认双触发；展开恢复不再把用户展开的顶层目录的直接子目录自动展开（`ensureFileChildren(..., false)`）；轮询在隐藏/最小化时跳过。实机：筛选 `gauge_2` 后清除，恢复 `postProcessing` 展开、`sampleSets` 折叠、`0/constant/system` 展开；Enter 可展开/折叠 `postProcessing`，其子目录 `sampleSets` 保持折叠。

### Mesh Scene、几何与主题

- **复用软件光栅缓冲**：每个可见场景一个 `OFSurfaceRaster`（`beginRaster(w, h, ss)`），`hideEvent` 与 `resetCaseData` 释放；同一缓冲区 `clear()` 复用，像素语义不变。审核基准（1195×695 / 1600×1000 offscreen）：1600×1000 Vectors/PointData **151–157 → 127–134 ms（-15–19%）**；1600×1000 Field/PointData **110–111 → 88–97 ms（-13–20%）**；1600×1000 Contour×4 **59–67 → 51–57 ms（-13–17%）**；1195×695 Vectors/PointData **79–88 → 72–77 ms（-8–12%）**；Vectors/Point 最高约 -31%。每可见场景常驻约 25 MB（1195×695）或约 49 MB（1600×1000），隐藏即释放。
- `mapColor()` 预解析色带（9,576 次调用 **0.49 → 0.018 ms**）；`Lock time` 下切场只读一次场；去掉重复 `layoutFieldBar()`。
- **场目录实时轮询**：签名纳入每个文件的 **size + mtime**（覆盖原地重写；新文件写一半后补完能恢复）；签名变化时重读当前场数值；读失败清签名、下个 tick 重试；**隐藏/最小化场景不轮询**（900 ms 周期不变）。实测 serial 签名约 **1.4–3.4 → 2.8 ms**，parallel 4 进程约 **24–26 → 25.5 ms**；`discoverFields` serial 约 11–20 ms、parallel4 约 56–65 ms。
- 2D 首次激活场重置 **roll = 0**；Plot 均值按有限值计数；Vectors 底图 40% 暗化仅在 glyph 非空且 opacity > 0 时生效；导出帧排除临时 Plot 探针与 toast（**按既有文档保留场景、HUD、图例与工具栏**，不含场工具条/边界列表）；`setBoundaryPanelVisible` 补 `layoutViewBar()`（开关 Boundaries 后视图条避让正确）。
- 死代码清理（保留行为）：`workbenchwindow` 未用成员；`wbmeshscene` 的 `m_fitBtn`、`polishPostButtons`、`m_fieldLabel` 等；`CodeEditor` 的 `maybeSave`/`toggleComment`/`fileSaved` 等；`OFIntelliSense` 的 `wordsForFile`/`globalWords`/`fileKeyFor`；`OFFieldReader::timeDirectories`；`OFMeshReader::readCellCount`/`patchColor`；`OFPostGeometry::cellCentre`/`epsilon`；`WbCase::formatNumbers`；`LanguageDetector::extensions`；`WbRunPanel::startTime`/`commandPreview`；`WbRibbon` 的未用方法与信号；`WbRuntimePanel::isReady`/`statusTitle`；`WbInspector::makeEmptyCard`；`WbCommandReference::commandNames`；`WbSimulationTree::mode`/`caseInfo`；`WbTheme` 12 个未用颜色与 `iconOnDark`；`WbConsole::appendClassifiedLine`/`insertClickedCompletion`（`isRunning()` 保留给 harness）；运行时内部 `m_workerStderr`/`m_scriptRuntimePath`/`m_lastCommand` 等死状态。

### 版本、构建、测试与文档

- 版本 3.0（按用户要求由 3.9.0 重编号；功能与审计内容相同）：`OpenFOAMGUI.pro`（`VERSION = 3.0`、`TARGET = OpenFOAMworkbench`，2027-01-02 更名；qmake 生成 `OpenFOAMworkbench_resource.rc` 3.0.0.0）、`src/main.cpp`（`3.0`）、`workbenchwindow.cpp`（Console 横幅 `OpenFOAM Workbench 3.0`、状态栏 `Workbench 3.0 · OpenFOAM 2606`）、`workbenchcommands.cpp` 关于框、`wbmeshscene.cpp` 角标 `WORKBENCH 3.0`、`debian/changelog`（顶部新增 3.0-1；历史 3.9.0-1 保留）、`build-deb.sh`（`openfoamgui_3.0-1_amd64.deb`）；历史 v3.8.x 条目保留原版本号。
- 最终 release（3.0 构建，由 3.9.0 重编号）：`release/OpenFOAMworkbench.exe` **2,659,328 字节**，2027-01-02 **00:28:17**，FileVersion/ProductVersion **3.0.0.0**，SHA-256 `8F3CBAFAFCF782BF57917A5215DA0109D48E801A557FCE6BE5A604A1FB411C12`；全量 clean 构建 **83.4 s**，**0 errors / 0 warnings**，**54 个 `object_script` 条目 / 55 个对象（36 源码 + 17 moc + qrc_resources + Win32 resource）**，`windeployqt` exit 0。3.9.0 时期的构建已由本次 3.0 构建取代（原“56 对象（38+18）”为误统计）。
- 测试：`tests/field_display_check`（影子 release、offscreen）**317/317 PASS**（synthetic 2,268 cells 4 iso + 400 arrows 4.35 ms；real damBreak readMesh 43.6 ms、5 iso 2.31 ms（4,196 tris）、glyphs 2.15 ms（399 arrows/9,576 tris））；`tests/surface_raster_check` **236 checks / 0 failures**；`tests/runtime_worker_check --mode=bench` **13/13 PASS**（echo 17 / pwd 17 / ls 23 ms，ready 15.4 s），`--mode=functional` **122/122 PASS**；静态校验（模板、网格、IntelliSense 设置与重生成 SHA-256 `F34B8F62…D9CB`、949,689 字节）全过。CUA 实机回归：版本栏 3.0、只读 Console 保留 Contour、重定向命令全量刷新、Apply 保留 workflow、`icoFoam` + `postProcess` 安静刷新保留 Contour 并跟到 0.5、Files 筛选/清除恢复展开、Enter 展开/折叠目录。
- **截图未重拍**（界面外观未变；旧截图状态栏仍显示旧版本文字，沿用现有说明）。文档同步更新 `README_CN`、`README`、`docs/workbench.md`、`docs/index.md`、`docs/build.md`、`docs/changelog.md`。
- 限制：F5 / 清理时间目录 / 以 `blockMesh`、`snappyHexMesh`、`renumberMesh` 为末步的工作流 / 失败 / 停止仍全量重载场景并重置视图；Console 非白名单命令也全量重载。Files 轮询只在 Files 页可见时进行（切回立即补齐；切到其他页期间不后台遍历）；筛选首次会加载全部目录（大算例可能短暂停顿）；安全上限仍 100,000 条目 / 深度 32。长算例场轮询（如 4 进程 × 500 时间目录）仍可能每次约 0.7–1.1 s，本轮未做两级前沿签名，`discoverFields` 仍会再 `resolve` 一次，场文件解析仍基于正则（1M 单元 vector 约 1.2–1.8 s），Plot/探针仍同步读所有时间；反向 Clip 在切面恰与网格面重合时的归属问题仅静态确认、本轮未改；没有为 `workbenchrun`/文件树新增独立单测，主要靠现有测试 + 基准 + CUA 实机；导出帧按既有文档保留 HUD / 图例 / 工具栏（临时探针 / toast 已排除）。

---

## 2027-01-01 — v3.8.1 Files 树完整展示大量文件（懒加载 + 可滚动）

### 问题

- 打开真实教程内层算例 `OpenFOAM-v2606/tutorials/multiphase/interFoam/laminar/damBreak/damBreak`（1,209 个文件 + 568 个目录 = **1,777 个条目**（把算例根目录自身也算上为 1,778 个目录项），其中 `postProcessing` 下只有 `sampleSets`，含 **501 个时间目录**，每个 `gauge_1.vtp` + `gauge_2.vtp` 两个文件，共 **1,002 个文件**）时，`WbSimulationTree::buildFileItems()` 在 `count > 1500` 时 `break`/`return`、且 `depth > 6` 截断，并一次性递归建出所有子目录：遍历到 `postProcessing` 时耗尽 1500 配额，导致 `system/`（7 个文件）、根目录 `Allclean` / `Allrun` / `f.foam` / `log.blockMesh` / `log.interFoam` / `log.setFields` 以及 `postProcessing` 后半部分被静默丢弃，Files 树无法完整展示。

### 修复（`src/wbsimulationtree.*`，本轮唯一行为变更 + 版本字符串）

- **懒加载**：只预先创建顶层与自动展开的 `0`、`constant`、`system` 及其直接子目录（如 `constant/polyMesh`）；其它目录（时间目录、`postProcessing`、`sampleSets` 等）先放占位子项，首次展开时才读取并创建；空目录或仅含隐藏项的目录不再显示展开箭头。
- **取消小上限**：删除 1,500 条目 / 深度 6 的截断，安全上限提高到 **100,000 条目 / 深度 32**（真实算例不会触及），1,777 条目全部可达。
- **滚动**：`QTreeWidget#WbFileTree` 设置 `ScrollPerPixel`（滚轮/触控板平滑滚动）、垂直滚动条 `ScrollBarAsNeeded`、`setAutoScroll(true)`；内容溢出时右侧出现竖向滚动条（9 px 样式沿用）；文件/目录 tooltip 显示相对路径（长名可悬停查看）；列宽仍随面板，不启用横向滚动。实测按 End / 滚动条可到底部看到 `system` 与根目录日志；展开 `postProcessing → sampleSets` 可见 501 个时间目录（`0.00119048 … 0.99707, 1`），展开一个时间目录显示 `gauge_1.vtp` / `gauge_2.vtp`。
- **筛选**：Files 模式输入过滤词时先 `ensureAllFilesLoaded()` 把所有未展开目录按需载入（不改变展开状态），再递归过滤，因此能搜到未展开目录里的文件（实测输入 `gauge_2` 共匹配 501 个 `postProcessing/sampleSets/<各时间>/gauge_2.vtp`，UI 一次可见约 27 行，并自动展开祖先）；清空后恢复。
- **实时刷新**：`fileTreeSignature()` 同步改为无小上限遍历（安全性仍 100,000 条目 / 深度 32，跳过隐藏项与 `processor0`），仍只比较路径、不因日志增长而重建；大文件树（>700 条目）轮询周期从 500 ms 放宽到 **1500 ms**，小算例仍为 500 ms（`setCase` / `refreshFilesIfChanged` 自适应）。重建设有展开/选中/滚动恢复，并适配懒加载（展开目录、祖先链、选中项所在路径会先按需载入；`scrollPos` 延迟到布局后恢复）。实测（临时复制的 1,777 条目算例）：展开 `postProcessing` 与 `sampleSets`、选中 `log.blockMesh`、滚动到底；外部新增 `system/zzz_newDict`、`postProcessing/zzz_newProbe`、根 `zzz_newRoot.txt` 后约 2–3 s 内出现，展开状态、选中项与滚动位置保持；删除后同样自动消失且状态保持。

### 版本、构建与文档

- 版本 3.8.1：`OpenFOAMGUI.pro`、`src/main.cpp`、`workbenchwindow.cpp`（Console 横幅 `OpenFOAM Workbench 3.8.1`、状态栏 `Workbench 3.8.1 · OpenFOAM 2606`）、`workbenchcommands.cpp` 关于框、`wbmeshscene.cpp` 角标 `WORKBENCH 3.8.1`、`debian/changelog`（3.8.1-1）、`build-deb.sh`、`OpenFOAMGUI_resource.rc`（3.8.1.0）。除版本字符串与 `src/wbsimulationtree.h/.cpp` 外，v3.8.0 的其它功能与文件不变。
- 最终 release：`release/OpenFOAMGUI.exe` **2,646,528 字节**，2027-01-01 **23:08:52** 构建，FileVersion/ProductVersion **3.8.1.0**，0 errors / 0 warnings，`object_script` 仍 54 项，`windeployqt` exit 0。
- `docs/images/files_tree.png` 用最终 3.8.1 构建在真实教程算例上重拍：`postProcessing → sampleSets` 已展开并滚动到尾部、`system` 展开显示 7 个文件、根目录日志全部可见，右侧竖向滚动条可见；窗口标题 `OpenFOAM Workbench`、状态栏 `Workbench 3.8.1`。README 两语言与 `docs/workbench.md` 的 Files 图注、章节、源码树注释与限制同步更新。
- 验证：无新增独立单元测试；本轮为 CUA 实机（完整展示 / 滚动 / 展开 / 筛选 / 实时刷新与状态保持）；v3.8.0 的静态校验与 `field_display_check` 317 项未变；详见 `docs/verification.md`。

---

## 2027-01-01 — v3.8.0 新外壳与多 Mesh Scene、分组数据条、Contour/Vectors、时间与视图锁定、透视/正交

### 窗口外壳与标题

- **Ribbon 顶部全宽 + Workspace 左侧 Dock**：`WorkbenchWindow` 仍是 `QMainWindow`，但 Ribbon 改由 `setMenuWidget()` 放到窗口顶部全宽（36 px 标签条，右侧仍是算例芯片、运行时、搜索与 Commands）；左侧 Workspace（Simulation / Files / Runtime / Setup / Properties）改为 `QDockWidget`（objectName `WbWorkspaceDock`），无标题栏、无拖动/关闭按钮，`allowedAreas` 仅 `LeftDockWidgetArea`，默认宽 380 px、最小 340 px；中心区域是 `QTabWidget`（场景标签 + 编辑器标签）。`setCorner(TopLeftCorner/BottomLeftCorner, LeftDockWidgetArea)` 使停靠在底部的 Console **只占中央工作区（Mesh Scene / 编辑器）下方，从 Workspace 右缘开始**，不再延伸到 Workspace 下面；实测 UIA（1920×1020 窗口）：`WbConsoleDock bounds=[426,747,1493,237]`、`WbWorkspaceDock bounds=[0,73,425,911]`。
- Console 仍是 `QDockWidget`（objectName `WbConsoleDock`，Closable | Movable | Floatable，允许停靠任意边或浮动；默认底部隐藏；状态栏 **Console** 按钮 / **Ctrl+\`** 切换；`workbench/consoleFloating`、`consoleDockArea`、`consoleFloatingGeometry` 写入 INI 的逻辑不变）。`workbench/outerSizes` 现在只保存 Workspace 宽度单项（旧 INI 的 `340, 1195` 两项仍兼容取第一项），恢复时用 `resizeDocks`；**Reset layout** 让 Console 回到底部隐藏、Workspace 显示且宽 380、Ribbon 折叠、当前场景 fit。本轮 CUA 实测为底部停靠与 UIA bounds，未重拍浮动/拖到侧边的 Console（沿用 v3.7 机制）。
- **窗口标题固定为 `OpenFOAM Workbench`**（构造函数与 `updateCaseHeader()` 两处），不再包含算例名或 2606，也不随算例变化；应用内 Ribbon 右侧仍保留算例芯片显示当前算例名/路径（tooltip 为完整路径）。Console 启动横幅标题为 `OpenFOAM Workbench 3.8 · targeting OpenFOAM v2606 (ESI)`，状态栏为 `Workbench 3.8 · OpenFOAM 2606`。

### 多个 Mesh Scene

- `WorkbenchWindow` 用 `m_scenes` 列表管理多个 `WbMeshScene`（`m_scene` 仍表示最近活动场景）。入口：中央标签栏右上角 **+** 按钮（objectName `WbAddSceneButton`，tooltip/可访问名 `New Mesh Scene`）；Ribbon **VIEW → Scenes** 组 **New Mesh Scene**（`Ctrl+Shift+N`）与 **Rename Scene…**（`F2`，仅当前为场景时）；命令面板两条 Workspace 动作；场景标签右键菜单；**双击场景标签**重命名。
- 命名：首个 `Mesh Scene`，后续取未占用最小序号 `Mesh Scene 2`、`Mesh Scene 3`…；重命名用 `QInputDialog`（标题 `Rename Mesh Scene`，提示 `Mesh Scene name:`，默认当前名；trim、非空、≤60 字符；取消不改；空名提示后重试）。改名即时更新标签与 tooltip（`名称 — 算例名` 或 `名称 — no case open`），Console 写入 `Added Mesh Scene — …` / `Renamed Mesh Scene — 旧 → 新` / `Closed Mesh Scene — …`。场景名保存在 QObject 动态属性 `wbSceneName`，**不写 INI**，重启回到单个 `Mesh Scene`。
- 场景标签始终排在编辑器标签之前；场景数 >1 时显示自绘关闭按钮 `WbSceneCloseButton`（18×18，tooltip `Close Scene`、可访问名 `Close Mesh Scene`），=1 时无关闭按钮且不可关闭（保证至少一个场景）；关闭当前场景优先切左邻，否则右邻。右键菜单：Rename Scene… / New Mesh Scene / Fit view / Save scene snapshot… / Close Scene（>1 时）。`Ctrl+W` 在编辑器上关编辑器，在场景上（>1）关场景。
- **每个场景独立保存显示状态**：字段、时间、Point/Cell、色带、表示（Field/Contour/Vectors）、Contour/Vectors 参数、相机、Slice/Clip、锁定状态、边界可见性/颜色等互不影响；新场景加载当前算例但默认 `None — patch colours`（不复制字段/相机，实测 Mesh Scene 保持 U 场时 Mesh Scene 2 为 patch colours，切回保留）。
- 算例生命周期仍是单算例模型：打开/刷新/运行结束会把当前算例 `setCase` 到**所有**场景；关闭算例清空所有场景（场景标签保留）；打开算例后切到当前/首个场景；编辑器标签可插在场景之后并正常打开/关闭（实测 GEOMETRY → Control Dict 打开 `controlDict` 位于场景标签后，关闭后场景仍在）。运行开始/结束切到当前场景（`workbenchrun.cpp` 4 处），运行结束对所有场景 `setCase`；运行中允许关闭场景（仅视觉，不中止命令）。
- 限制：N 个场景各自持有一份网格/场数据，打开/刷新/运行结束会同步加载到所有场景，大网格/多场景更慢；场景列表与自定义名不持久化；暂不支持跨场景“锁定时间/视角联动”（每场景独立锁定）；没有场景标签拖拽重排。

### Mesh Scene：重新归类布局

- **顶部右侧工具条**分三组（上方 8 px 小标题 `VIEW` / `POST` / `EXPORT`，组间细分隔线）：VIEW = `Boundaries`、`Dimensions`、`Shape only`、`Wireframe`；POST = `Slice`、`Clip`、`Plot`；EXPORT = `Export PNG`。`Fit` 从顶部移到底部视图条，`Animation…` 移到 DISPLAY 行。场景宽 < 1080 px 时紧凑文案缩短为 `Bounds / Size / Shape / Wire` 等。
- **数据/时间/显示三行**（`QFrame#WbFieldBar`，位于 HUD 下方、左上叠加；左侧 HUD 仍显示 MESH SCENE / 算例名 / 网格统计 / 域尺寸）：
  - **Row 1 · DATA**：`FIELD` 下拉（`None — patch colours` + 场列表）、`COMP`（仅向量场：Magnitude/X/Y/Z）、`DATA`（Point Data / Cell Data；**Contour 模式下禁用并变灰**，因 Contour 固定用顶点插值）、错误标签。
  - **Row 2 · TIME**：交通控制 `|◀`（首）、`◀`（上一个）、`▶/⏸`（播放/暂停，450 ms 循环）、`▶`（下一个）、`▶|`（末）；TIME 下拉；0-based 帧索引数字框（可输入）；`max is N`；**Lock time** 按钮（选中时文案 `Time locked` 并高亮）。锁定后时间下拉/步进/播放/帧索引全部禁用、播放停止；场目录实时刷新时保持当前时间（时间列表与 `max is` 仍更新），当前时间被删除时回退最新可用；解锁恢复；锁定下切换字段尽量保持同一时间值，否则用最新。实测：`◀` → 0.45、帧 9、`max is 10`；锁定后新增 `0.55` 目录时保持 0.5 且 `max is 11`，解锁 `▶|` 到 0.55，删除 0.55 后自动回 0.5、`max is 10`。
  - **Row 3 · DISPLAY**：`DISPLAY` 下拉 **Field / Contour / Vectors**；右侧按表示显示上下文控件：Contour → `LEVELS` 步进（1–10，默认 4）、`LEVELS=1` 时出现的 `ISO` 滑块（0–1000 映射 [min,max]，右侧实际值，默认 500）、`OPACITY` 滑块（0–100%）；Vectors → `DENSITY`（1–10，默认 5，目标箭头数 `80 + 60×density` = 140–680）、`SCALE`（0.2×–5.0×，默认 3.0×）、`OPACITY`；行尾固定 `Palette…`、`Labels…`、`Animation…`（无场时禁用）。
  - **Row 4 · 平面工具行**（仅 Slice/Clip 激活时出现）：`SLICE`/`CLIP`、`AXIS` X/Y/Z、`POS` 滑块 + 数值、`Invert`（仅 Clip）、`Close`。
  - 场列表为空时隐藏整个数据条；有场列表但未选场时只显示 FIELD 行与 Palette/Labels/Animation（Animation 禁用）。**Slice / Clip / Plot 只作用于 Field 表示**：切到 Contour/Vectors 会自动关闭 Slice/Clip 与 Plot 并禁用其按钮；Vectors 可叠加在 Wireframe/Shape only 之上。图例位置随数据条高度动态下移；图例副标题：Field `t = 0.5 · Point Data · Cool to Warm`，Contour `t = 0.5 · Contour ×4 · Cool to Warm`，Vectors `t = 0.5 · Vectors · Cool to Warm`，Slice/Clip 沿用 `t = … · SLICE Z = … · Point`，inverted 后缀保留。
- **自适应取景**：场激活时网格自动取景到“数据条底部与底部视图条之间”的可用画布（`viewOrigin()` 以可用区中心为原点，`viewAutoFit()`：2D 前视自然尺寸 ≈0.53·min(w,h)、3D 等轴测 ≈0.66·min(w,h)，按 0.94×可用高度/自然尺寸缩放并夹在 [0.32, 1.15]；用户滚轮 `m_zoom` 仍是相对倍率，Fit/轴视图重置为 1）。实测 Field 下 Console 隐藏时 2D 网格约 380 px 高、3D 立方体约 400 px，均完全位于数据条下方；Console 停靠底部时场景变矮，网格自动缩小完整显示。无场/patch 颜色视图仍用旧的 0.535 高度原点与缩放。

### 底部视图条、透视/正交与视图锁定

- 底部视图条 `WbViewBar`（仅 Mesh 状态且场景宽≥760、高≥360 显示；水平居中、避让右下 Boundaries 面板）扩展为：`+X −X +Y −Y +Z −Z | ISO Fit ↺ ↻ | Persp/Ortho | Lock/Locked`。前 10 个为 32×24 按钮，`Persp/Ortho` 与 `Lock` 为 48×24；组间分隔线。tooltip/可访问名：`View from ±X/±Y/±Z`、`Isometric view`、`Fit mesh to view`、`Rotate view ±90 degrees`、`Perspective/Orthographic projection`、`Lock/Unlock view`。
- **透视/正交**：默认 **Perspective**（按钮 `Persp` 高亮）；点击切到 Orthographic（`Ortho`）。透视用相机 FOV 32°（`projectCameraPoint()` 的 `distance − z` 分母），正交去掉 z 项为平行投影；网格、边界面、Slice/Clip、Contour、Vectors、探针拾取与 Plot 都走同一投影；不影响 ViewCube/坐标轴方向。实机：3D 立方体透视近大远小、Ortho 平行（`field_point_3d.png` 对 `field_point_3d_ortho.png`）；2D/3D 均生效。
- **Lock view（锁定视图）**：锁定后鼠标拖拽轨道/平移、滚轮缩放、双击 Fit、底部 ±X/±Y/±Z/ISO/Fit/↺/↻、Persp/Ortho 全部禁用（按钮灰显、`Locked` 高亮、光标改箭头）；图例点击（改色带/标签色）与 Plot 探针点击仍可用；不阻止改场/时间/显示/Contour/Vectors。与 Lock time 独立；新算例/清除算例时两者重置为未锁定；每场景独立；不写 INI。Time lock 与 View lock 均不阻止 Snapshot/Animation。实测（`mesh_scene_locks.png`）：Time locked 时时间控件灰显、Locked 时视图条控件灰显。

### Contour（云图/等值线/等值面）与 Vectors（矢量云图）

- 新增几何模块 `src/offielddisplay.*`（`tests/field_display_check/` 验证）：`ofIsoSurfaces()` 对每个单元按“质心 + 每个单元面扇形三角化”分解为四面体并做 marching tetrahedra；顶点值取 Point Data 顶点平均（`m_pointValues`），质心值取 cell 值；相邻单元共享面使用同一顶点值/位置，公共面截线一致；输出 `QVector<OFIsoSurface>{value, triangles}`（世界坐标），不输出退化/NaN 三角形。iso 等于全局 min/max 时为空（单级滑块两端无等值线属预期）。
- **Contour**：`LEVELS>1` 时等值取 `min + range×(i+1)/(levels+1)`（i=0…levels−1；默认 4 → 0.2/0.4/0.6/0.8 位置）；`LEVELS=1` 取 `ISO` 滑块；每级颜色 = 该 iso 值在色带上的颜色（`mapColor`，含 inverted）；用 `OFSurfaceRaster` 软件光栅化（总三角形 ≤16,000 时 2x 超采样，否则 1x；z-buffer；双面光照 `0.70+0.34|N·L|`）；`OPACITY` 作为 alpha。2D 薄层网格的等值面是穿过单元层的薄片，投影读作等值线（`mesh_scene_contour.png`：damBreak alpha.water 4 级）；3D cavity U 模长 4 级为等值面曲面（`mesh_scene_contour_3d.png`；阶梯/棱面感来自单元级四面体化，不是平滑等值面）。实测 `LEVELS=1` 时 ISO 滑块布局正常、值 1.954；`DATA` 在 Contour 下禁用（固定 Point Data）。
- **Vectors**：`ofVectorGlyphs()` 生成箭头（3 棱柱轴 + 8 段圆锥头，固定 24 三角形/箭头）；`ofGlyphCells()` 空间分箱选点（2D 薄网格按 2D、否则 3D；每箱取 |v| 最大，确定性）；箭头位于单元中心，方向为单元向量方向；长度 `L = spacing×1.6×lengthScale×sqrt(|U|/max|U|)`（场景端先对向量做 sqrt 压缩，方向不变）、`head = min(0.26×spacing, 0.55L)`、`shaft = min(0.085×spacing, 0.45×head)`；`spacing` 2D 为 sqrt(面积/单元数)、3D 为 cbrt(体积/单元数)。场景端：目标箭头数 `80+60×DENSITY`；底图场以 40% 亮度绘制（PointData 与 CellData 两路径均调暗）；箭头颜色 = 活动标量（默认 U 模长，或 X/Y/Z 分量）的色带颜色并把暗端提亮（`0.92×c+30`），光照 `0.80+0.32|N·L|`；`OPACITY` 控制箭头 alpha；箭头画在场之上（z-buffer 只排序箭头，底图不遮挡箭头）。标量场选 Vectors 会被拒绝并 toast 提示；Vectors 关闭 Slice/Clip/Plot；Wireframe/Shape only 下仍可叠加箭头。实测：damBreak 默认 DENSITY=5 生成 379 个箭头；2D 风向/涡结构见 `mesh_scene_vectors.png`，3D cavity 见 `mesh_scene_vectors_3d.png`。
- 性能（`tests/field_display_check/selftest.log`，真实 damBreak 2,268 cells）：5 级 iso 5.88 ms（4,196 tris）、Glyph 399 箭头/9,576 tris 3.90 ms、`ofGlyphCells` 0.17 ms（`readMesh` 88 ms 含 I/O）；合成 2,268 cells：4 级 iso 4.83 ms（2,452 tris）、Glyph target 400（400 箭头/9,600 tris）5.40 ms。自测 **317 checks / 0 failed**。`tests/field_display_check/` 含 `field_display_check.pro`、`main.cpp`、`README.md`、`selftest.log`、`images/` 3 张预览图（`iso_surface_preview.png`、`contour_glyphs_preview.png`、`glyphs_3d_preview.png`）。

### 版本、构建与文档

- 版本 3.8.0：`OpenFOAMGUI.pro`、`src/main.cpp`、`src/workbenchwindow.cpp`（Console 横幅 3.8、状态栏 `Workbench 3.8 · OpenFOAM 2606`）、`src/workbenchcommands.cpp` 关于框（OpenFOAM Workbench 3.8）、`src/wbmeshscene.cpp` 角标 `WORKBENCH 3.8`、`debian/changelog`（3.8.0-1）、`build-deb.sh`、`OpenFOAMGUI_resource.rc`（3.8.0.0）。`.pro` 新增 `src/offielddisplay.cpp/.h`。
- 最终 release：`release/OpenFOAMGUI.exe` **2,642,944 字节**，2027-01-01 **22:26:42** 构建，FileVersion/ProductVersion **3.8.0.0**，0 errors / 0 warnings，`object_script` 54 项（新增 `offielddisplay.o`）；`windeployqt` 已执行。
- 新增测试：`tests/field_display_check/`（317 checks，含 3 张预览与性能基准；构建/运行见 README）。既有 `colormap_preview` 194、`surface_raster_check` 236、`runtime_worker_check` 122/88/13/10/8 与模板/网格/IntelliSense 静态校验本轮均保持通过。
- 截图（均来自 3.8 构建）：重拍同名 `field_point_data`、`field_cell_data`、`field_point_slice`、`console_dock`、`field_point_3d`、`field_point_3d_slice`、`field_point_3d_clip`、`field_point_3d_clip_inverted`（现显示 Workbench 3.8 与新布局）；新增 `mesh_scene_contour`、`mesh_scene_vectors`、`mesh_scene_vectors_3d`、`mesh_scene_contour_3d`、`mesh_scene_multi`、`mesh_scene_locks`、`field_point_3d_ortho`。`mesh_workspace.png`、`field_view.png` 等旧图未重拍，保留为历史/功能参考，不再作为当前布局主图。
- 限制：未重跑完整 Run Workflow/求解；场景列表与名字不持久化、跨场景锁定不联动、场景不可拖拽重排；浮动 Console/拖动 Workspace 未在本轮 CUA 实拍；Contour iso 等于 min/max 为空、3D 等值面为单元级四面体化（有棱面/阶梯感）；半透明 Contour/Vectors 用 z-buffer 不排序（重叠半透明面可能不混合）；Vectors 不适用于标量场、长度按 sqrt(|U|/max) 压缩、底图变暗 40% 是刻意的可读性设计；Contour 固定用 Point Data 顶点插值（DATA 不可切换），Slice/Plot 仅 Field；极窄窗口（<~900 px）数据条控件可能偏挤；大网格多场景同步载入会变慢；v3.7 的限制（WSL v2206 实跑、v2606 无二进制、GIF 等）保持。

---

## 2027-01-01 — v3.7.0 可停靠 Console、实时刷新、持久化命令 worker、Point/Cell Data、色带预设与视图控制

### Console：可停靠 / 可浮动的面板

- `WorkbenchWindow` 把 Console 从固定在中央栏底部的分栏改为 `QDockWidget`（objectName `WbConsoleDock`，标题 `Console`，内嵌原有的 `WbConsole`）。默认仍隐藏并停靠在底部；状态栏右侧 **Console** 按钮或 **Ctrl+\`** 切换显示/隐藏，运行命令时照旧自动展开。旧 Console 功能（命令输入、Tab/选项/路径补全、Stop、输出/CONSOLE 标签、清空、保存日志）不变。
- `allowedAreas = AllDockWidgetAreas`，`features = Closable | Movable | Floatable`：拖动标题栏可停靠到左/右/上/下，或拖出成独立浮动窗口；双击标题栏浮动/回停；标题栏 × 关闭后状态栏按钮同步取消选中；Console 自带的隐藏按钮同样会隐藏 dock。通过状态栏重新显示时按停靠位置调整尺寸：左右停靠宽约 420 px；上下停靠高 `clamp(窗口高度×24%, 180, 320)` px；浮动时显示、置顶并激活。
- 持久化到用户 INI：`workbench/consoleFloating`、`workbench/consoleDockArea`、`workbench/consoleFloatingGeometry`。下次启动仍保持隐藏，点 **Console** 后以保存的停靠位置/浮动几何出现；**Reset layout** 取消浮动、回到底部并隐藏。
- 实机（release）：底部停靠正常；点标题栏浮动按钮后 INI 写入 `consoleFloating=true` 并保存几何（浮窗是独立顶层窗口，未在 CUA 截图中捕获）；**Ctrl+\`** / 状态栏切换、标题栏关闭同步均有效。

### Files 文件树与 Mesh Scene 场目录实时刷新

- **Files 树**：`WbSimulationTree` 新增 500 ms `QTimer` 轮询 `fileTreeSignature()`。签名只记录绝对路径（不看文件内容/大小/mtime），遍历深度 ≤ 6、条目 ≤ 1500，跳过隐藏项与根目录 `processor0`；只有签名变化才 `rebuildFiles()`，重建时保存并恢复文件夹展开状态、选中路径与滚动位置（`setMode(Files)` 立即检查一次；算例关闭/清空时停止计时器）。日志持续增长不会触发重建。
- **场目录**：`WbMeshScene` 新增 900 ms `QTimer` 调用 `refreshFieldCatalogLive()`。签名基于 `OFCaseSourceUtil::resolve()`：串行时列 `timeRoot` 下各时间目录的文件名列表，并行时包含所有 `processor*` 时间目录；只有字段列表或时间列表变化才重载 FIELD/TIME。重载保留当前字段与向量分量；原先在最新时间则跟随新的 latest，否则保留用户选的时间；不重置相机、Slice/Clip、Plot 与播放状态；字段消失时停止播放、关闭 Plot、清空场状态；动画导出期间跳过轮询。
- 实机（damBreak，t=0.5 为 latest）：在算例外复制 `0.5`→`0.55`（仅补 `alpha.water`）后，约 2.6 s 内 TIME 自动从 0.5 变为 0.55、图例变为 `t = 0.55`；Files 树出现 `0.55`，已展开的 `0`、`constant` 保持展开。轮询周期为 500/900 ms，实际可见延迟通常 0.5–2 s；只检测目录/文件名变化，**不检测文件内容追加**。

### Runtime：持久化命令 worker

- `WbRuntime`（`src/wbruntime.*`）新增持久化命令 worker：`warmUp()` 启动 `wsl.exe -d <distro> -- bash --noprofile --norc`（本地 POSIX shell 为 `bash --noprofile --norc`），worker 启动时 source 配置的 OpenFOAM bashrc 一次并打印 READY（携带 worker pid），boot 超时 30 s；之后命令不再各自启动 `wsl.exe`/重新 source。
- 协议：宿主经 stdin 发送 `OFWB_EXEC <runId> <pidfile> <base64-script>`；worker 用 `base64 -d` 还原脚本，在 `set -m` 的后台子 shell（独立进程组）中执行，fork 后立即把 `$!` 写入 pidfile，合并 stdout/stderr 流式回传，以 RS(`\x1e`) 包裹的 `OFWB_BEGIN_<runId>` / `OFWB_END_<runId>:<rc>` 标记起止（`OFWB_READY:<pid>`、`OFWB_BOOT_FAIL`）。worker 自身 stderr 单独读取并丢弃（上限 4 KB），避免 `[1]+ Terminated` 等任务控制噪声混入命令输出。
- 回退：worker 未就绪（WSL 冷启动、首个命令早于 READY）、启动失败、冷却期内、运行中退出或 6 s 内未确认 BEGIN 时，自动走 legacy（每条命令一次 `wsl.exe` + 临时脚本，stdin 重定向 `/dev/null`）。boot 失败/超时后该配置进入 15 s 冷却再尝试重建。停止命令经 pidfile 杀整个进程组（TERM，1.5 s 后 KILL，再 1.5 s 仍无 END 则丢弃并重启 worker）；正常停止后 worker 保留，可立即执行下一条命令。应用退出/析构会清理 worker 与子进程、遗留脚本/pidfile；配置（backend/distro/bashrc/shell）变化时延迟到运行中命令结束后重启 worker。legacy 的停止改为通过临时脚本文件杀进程组（规避 `wsl.exe` 展开 `bash -c` 中 `$` 变量的问题，旧实现的 stop 会残留进程）。
- 只读诊断 API：`isWorkerReady()`、`workerMode()`（`disabled` / `unavailable` / `available` / `booting` / `ready` / `running` / `boot-failed`）、`workerError()`、`lastRunUsedWorker()`。启动工作台前设置 `OFWB_RUNTIME_DIAGNOSTICS=1` 时，Console 输出 `[worker] ready pid=… after … ms`、`[worker] dispatch via=worker|legacy …`、`[worker] boot failed: …` 等行（默认关闭）；设置 `OFWB_RUNTIME_LEGACY=1` 可强制 legacy 做对照（Windows Git Bash 本地 shell 后端不启用 worker）。
- 基准（同一份 `WbRuntime`，QCoreApplication harness，WSL 热态，n=7，`run()`→`finished`；日志在 `tests/runtime_worker_check/results/bench-worker.log`、`bench-legacy.log`、`legacy-frozen.log`）：最终一轮 worker 中位 `echo hello` **21 ms**（19–22）、`pwd` 17 ms、`ls system | head -3` 22 ms（更早一轮 15（13–17）/13/21 ms；lead 独立复跑 22 / 19 / 23 ms）；新代码强制 legacy 为 1035 / 885 / 738 ms（更早一轮 806 / 1018 / 805 ms）；冻结旧实现为 768 / 703 / 713 ms（更早一轮 845 / 785 / 887 ms）。冷 WSL 下 `warmUp()`→READY 实测 15.9 s；热 WSL 约 0.7–1.2 s（最终 bench 复跑 1.23 s，另有一次 2.3 s 记录）。冷启动场景中 READY 之前发出的 `echo` 走 legacy 耗时 5.97 s，READY 后为 21 ms；因此冷启动后的第一条命令可能仍走 legacy，之后走 worker。
- 应用内实测（release，热 WSL，damBreak）：按 Enter 后固定等待 100 ms 读取界面，`echo …` 已显示 `Completed`（3/3 连续通过；旧构建同条件约 0.8–0.9 s）；`foamListTimes -latestTime` 返回 `0.5`；`sleep 20` 运行中显示计时，点击 Stop 后约 1.6 s 内显示 `Stopped by user`、进程组被终止，随后 `echo` 仍立即完成（worker 存活）。
- 功能测试：`tests/runtime_worker_check/`（`main.cpp`、`runtime_worker_check.pro`、`runtime_legacy_check.pro`、README、`legacy/` 冻结旧实现、`results/`）：worker 路径 **122 PASS / 0 FAIL**，强制 legacy 88 PASS，bench 13 PASS、bench-legacy 10 PASS、冻结旧实现 8 PASS；覆盖停止与残留检查、错误 bashrc 回退与恢复、worker 崩溃恢复、配置变更、6 s 协议超时重放、析构清理。构建目录已清理，运行时会按 README 自建 `build/`/`build-legacy/`。

### Mesh Scene：Point Data / Cell Data

- FIELD 条新增 **DATA** 下拉：`Point Data`（默认）/ `Cell Data`，仅激活场时显示。`Cell Data` 保持原有逐 cell 平涂颜色；`Point Data` 先计算顶点值：对每个面把其 owner（以及 neighbour）单元的值累加到该面所有顶点，再按每个顶点的累加次数取平均（无贡献顶点为 NaN）。边界面/切片/裁剪多边形按顶点值做 Gouraud 插值，得到更平滑的场。
- 实现：新增自包含软件三角形光栅器 `src/ofsurfaceraster.*`（仅 QtGui/QtCore + C++17，无 OpenGL）：屏幕空间 Gouraud、线性深度 z-buffer、top-left 填充规则、不透明 SSE2 快路径；`WbMeshScene` 在可见面 ≤ 14,000 时用 2x 超采样，否则 1x；输出透明底、预乘 ARGB32 图像，再叠 0.8 px 半透明 cell 细边（Shape only 不画边）；Wireframe 仍用 Cell Data 颜色。`tests/surface_raster_check/` 自测 **236 checks / 0 fail**；1080p 40k 三角形基准（1x `addTriangle`）mesh-40k 24.7 ms、random-40k 80.6 ms、stress-40k 308 ms、large-40k 545 ms，2x 约 2.2–3.9×（详见其 README）。
- Slice / Clip 的 Point Data：`OFPostGeometry` 的多边形每个顶点记录来源 cell 边 `OFPostSample{a,b,t}`，顶点值按 `lerp(pointValue[a], pointValue[b], t)` 插值（`b < 0` 取 a）；`WbMeshScene::paintPostPointData()` 用与 Cell Data 相同的光照对截面/裁剪边界面做顶点插值光栅化，NaN 顶点回退到所属 cell 值。Cell Data 路径不变。2D damBreak 实测：Point Data 边界场平滑；Slice Z（t=0.5，z=0.0073）与 Clip X（0.292）在 Point Data 下正常，图例分别显示 `SLICE Z = 0.0073 · Point`、`CLIP X = 0.292 · Point`。3D cavity（1,000 cells / 3,300 faces / 3 patches，t=0.1，U 模长）实测：Point Data 平滑场、Slice Z/X、Clip X 与 Invert 均正常，图例显示 `SLICE Z = 0.05 · Point`、`CLIP X = 0.05 · Point`、`… · Point · inverted`；详细记录见 `docs/verification.md`。
- 限制：顶点值是**近似**（由相邻 cell 值按面出现次数平均，不读取 OpenFOAM 的 `boundaryField` 或插值库）；并行算例不合并 processor 界面两侧顶点（各侧只用本侧单元平均）；Point Data 是 CPU 软件光栅化，极大网格/重度过绘制时比 Cell Data 慢（动画每帧重新光栅化）；图例/Plot/导出的数值范围仍来自 cell 值（Min/Max 不变）；边界面中任一顶点无有效顶点值时该面不绘制（切片/裁剪则回退到 cell 值）。实测：damBreak `alpha.water` t=0.5 默认 Point Data，图例副标题 `t = 0.5 · Point Data · Cool to Warm`，场平滑；切 Cell Data 后为 `Cell Data`、可见方块状 cell 颜色；切回正常。

### 色带预设、标签颜色与边界颜色

- 新增 `src/ofcolormap.*`：16 个 ParaView 风格预设（数据取自 ParaView 官方 `ColorMaps.json`，`OFColorMaps::presets()` / `find()` / `colorAt()` / `defaultPresetName()`），Cool to Warm 与原硬编码场色带一致；`src/ofcolormapdialog.*` 实现 ParaView 风格 **Choose Preset** 对话框（两列卡片、渐变条、搜索过滤、Invert、底部预览、OK/Cancel、双击应用、键盘操作，默认 760×560、最小 600×420）。预设：Fast、Turbo、Cool to Warm、Cool to Warm (Extended)、Black-Body Radiation、X Ray、Inferno (matplotlib)、Black, Blue and White、Blue Orange (divergent)、Viridis (matplotlib)、Cold and Hot、Linear Green (Gr4L)、Rainbow Desaturated、Blue - Green - Orange、Rainbow Uniform、Yellow - Gray - Blue。`tests/colormap_preview/` 含 README、`selftest.log`（194 checks PASS）与 `screenshots/` 9 张图 + `swatches/` 17 张色带条。
- FIELD 条新增 **Palette…**（打开 Choose Preset）与 **Labels…**（`QColorDialog` 选图例标签颜色）；点击图例左键同样打开预设，右键打开标签颜色。默认色带 Cool to Warm、默认标签色 `#E8F2FF`。选中预设/Invert 后立即重算场色、图例渐变与标签；`Palette…`/`Labels…` 在未选场时仍可点（用于后续显示）。图例副标题格式：普通 `t = 0.5 · Point Data · Cool to Warm`（inverted 追加 ` (inverted)`）；Slice/Clip 为 `t = 0.5 · SLICE Z = 0.0073 · Point`（Clip inverted 追加 ` · inverted`）。实机：选 Viridis 后场与图例变 Viridis、副标题显示 `Viridis (matplotlib)`；Labels… 选黄色后标题/副标题/刻度全部变黄。
- 边界面板：标题栏新增 **Reset**；每行色点改为可点击按钮 `WbBoundarySwatch`（tooltip `Change the colour of …`），点击打开 `QColorDialog`（标题 `Boundary colour — <patch>`）；确认后更新色点、图例色与场景中该 patch 的边界面颜色；切换场（None 再回来）与 F5 重载网格仍保留；**Reset** 恢复 `OFMeshReader::colorForPatch()` 默认色。实机：leftWall 改绿→色点与壁面变绿，Reset 后恢复默认（测试后已复位）。新建/重新打开算例（`resetCaseData`，含运行后刷新）会清空 override；override 不写入 INI。
- 持久化说明：色带预设、Invert、标签颜色只在当前会话内跨算例保留（`resetCaseData` 不重置），不写入 INI，重启恢复默认；边界 override 见上。

### 视图条（ParaView 风格）

- Mesh Scene 底部新增横向视图条 `QFrame#WbViewBar`（objectName `WbViewBar`，仅 Mesh 状态且场景宽 ≥ 760、高 ≥ 360 时显示，水平居中偏下、距底 22 px；边界面板打开时自动左移避让，Console 停靠底部时位于其上方）。10 个 32×24 按钮：`+X −X +Y −Y +Z −Z ISO Fit ↺ ↻`；tooltip/无障碍名为 `View from ±X/±Y/±Z`、`Isometric view`、`Fit mesh to view`、`Rotate view ±90 degrees`。
- 行为：±X/±Y/±Z 设轴对齐视图并清 roll/zoom/pan；ISO 回默认等轴测（yaw −32°、pitch 24°）；Fit 重置缩放/平移/roll；↺/↻ 绕视图轴累加 ±90° roll（归一化到 [−180°, 180°]）。`rotateToCamera()` 在 yaw/pitch 之后应用 roll，因此网格投影、ViewCube、坐标轴与探针拾取一致旋转；`fitView()`/重载算例把 roll 归零。左键拖拽旋转、右键/中键平移、滚轮缩放不变；未做透视/正交切换、任意滚转角输入、相机保存/书签、等值面/流线/体渲染。
- 实机（release）：2D damBreak 上 −Y、+X 轴视图、ISO、Fit、↺↻ +90° 均生效；3D cavity 上 U 模长 Point Data、−Y、+Z、↺/↻ +90°、Fit、ISO 均正常，旋转时 ViewCube/坐标轴同步；底部视图条与 Boundaries 面板、Console dock 不重叠。其余轴按钮与详细记录见 `docs/verification.md`。

### 版本与文档

- 版本号 3.7.0：`OpenFOAMGUI.pro`、`src/main.cpp`、`src/workbenchwindow.cpp`（两处）、`src/workbenchcommands.cpp` 关于框（OpenFOAM Workbench 3.7）、`src/wbmeshscene.cpp` 场景角标、`debian/changelog`（3.7.0-1）、`build-deb.sh`、`OpenFOAMGUI_resource.rc`。
- `.pro` 新增源文件：`src/ofcolormap.cpp/.h`、`src/ofcolormapdialog.cpp/.h`、`src/ofsurfaceraster.cpp/.h`。
- 新增测试/预览目录：`tests/colormap_preview/`（README、`selftest.log` 194 PASS、`screenshots/` 9 张 + `swatches/` 17 张）、`tests/surface_raster_check/`（README、`selftest.log` 236 PASS、`images/` 20 张）、`tests/runtime_worker_check/`（`main.cpp`、`runtime_worker_check.pro`、`runtime_legacy_check.pro`、README、`legacy/`、`results/`）。
- 新增/更新截图：`field_point_data.png`、`field_cell_data.png`、`colormap_presets.png`、`console_dock.png`、`field_point_slice.png`，以及 3D 的 `field_point_3d.png`、`field_point_3d_slice.png`、`field_point_3d_clip.png`、`field_point_3d_clip_inverted.png`；旧 `field_view.png` 等 3.5/3.6 截图保留。
- 最终 release 构建通过：`release/OpenFOAMGUI.exe` 约 2.5 MB（2,499,584 字节，2027-01-01 21:14 构建；53 项对象，0 errors / 0 warnings），`windeployqt` 部署完成。
- 限制：真实运行仍只支持 WSL OpenFOAM v2206（命令目录/模板针对 v2606）；不提供等值面、流线、体渲染、任意方向切面与 `boundaryField` 采样；GIF 无抖动/透明；Plot 为快照式；编辑器 `fvSchemes default` 聚合、数值键无候选；v3.7 未重跑完整 Run Workflow（仅局部命令冒烟）；3D Point Data/Slice/Clip 与视图条的实测记录见 `docs/verification.md`。

---

## 2027-01-01 — v3.6.0 关键词设置补充、并行/时间序列与后处理（Slice / Clip / Plot / 动画）

### 编辑器：对应文件的关键词按空格 → 可选设置（vscode-openfoam 驱动）

- 词库生成器 `tools/generate_openfoam_intellisense.py` 重写：除了原有的 `files.{keys,values}` / `global.{keys,values}`（与 v3.5 逐字节一致），现在直接调用随附 `vscode-openfoam` 的补全引擎（`out/core/*.js`，含 102 个求解器、161 个工具与类型知识库），在真实 v2606 教程文件上下文与合成的字典上下文中采集 `getCompletions` 候选，并与 `data/keywords` 的 observed values 合并，写出 `settings`（59 个文件 / 1,040 个关键词 / 12,475 个候选）与 `globalSettings`（542 个关键词 / 3,875 个候选）。JSON 从 112 KB 增至 949,689 字节，生成约 3 秒、SHA-256 可复现（`F34B8F6272AD1B75694AA1016DF7C7091E7EF8C6DDA474F5D4FFFD785F22D9CB`）。
- `OFIntellisense::valuesForKeyword(filePath, keyword)`：先按文件（`U.air→U`、`alpha.water.air→alpha.water` 等后缀回退）查该关键词的设置值，未知文件才用全局表；不会把别的文件的同名值串进来。`OFSuggestion` 新增 `detail`（右侧类型标签，如 `boundary condition`、`write control`、`solver · incompressible`），并加构造函数以兼容旧 `{text, kind}` 写法与零警告构建。
- 编辑器行为：在 OpenFOAM 字典中键入 `writeControl` 后按 **空格**，弹出该关键词的候选设置（`timeStep / runTime / adjustableRunTime / clockTime / cpuTime …`）；在 `0/U` 的 `boundaryField` 中键入 `type ` 得到 269 个边界条件，输入 `value ` 得到 `uniform 0 / uniform (0 0 0) / nonuniform List<scalar>`；`fvSchemes` 的 `default`、`div(phi,U)` 等键、`fvSolution` 的 `solver/preconditioner/smoother`、`decomposeParDict` 的 `method`、`transportProperties` 的 `transportModel`、`blockMeshDict` 的 `type` 等同样可用。按空格/输入字母继续过滤（候选项带 `detail`），**Tab / Enter / 空格** 接受，Esc 关闭；多词值（如 `uniform (0 0 0)`、`bounded Gauss upwind`）按整段值替换插入；数值型键（`endTime`、`deltaT`、`tolerance` 等）没有候选，不弹窗。
- 新增 `tests/validate_intellisense_settings.py` 校验数据；`tests/editor_preview` 支持传入任意键入片段并合成弹出卡片截图（`editor_settings.png`、`editor_bc_settings.png`）。

### Mesh Scene：并行 processor* 算例、时间播放、Slice / Clip、Plot over Time 与动画导出

- **并行算例读取（类似 ParaView 读取 processor*）**：新增 `OFCaseSource`（`ofcasesource.*`）统一判断读取布局——根目录有重建结果且不旧于 processor 时用串行；processor 结果更新、根目录没有结果或没有网格时自动切换到 `processor0…N`。`OFMeshReader` 合并所有 processor 的网格（顶点/面索引偏移、owner/neighbour 单元偏移、同名 patch 合并，去掉 `procBoundary*`/`processor` 类内部补丁，补齐 neighbour 数组）；`OFFieldReader` 按同样顺序拼接各 processor 的 `internalField`，并处理分解后常见的“部分 processor 为 uniform、部分为非 uniform”（如 t=0 的 alpha.water 干区）——按 owner 统计各 processor 单元数后展开 uniform 值。状态栏/HUD 显示 `parallel ×N`，Simulation 树的 Fields 与 Latest time 也跟随 processor 结果。实测 4 进程 damBreak：2,268 cells、5 patches、`alpha.water`/`U` 数值与串行算例一致。
- **时间序列播放**：FIELD 条新增 **▶ / ⏸**，每 450 ms 前进一个时间目录并循环（`0 → 0.05 → 0.1 → 0`），图例、色带与 HUD 时间同步更新；切换场、关闭场工具、切换标签/最小化或网格重载时自动停止；任务栏按钮有禁用态样式。
- **Slice / Clip（类似 ParaView）**：新增 `OFPostGeometry`（`ofpostgeom.*`），从 owner/neighbour 构建单元→面、单元包围盒与中心。工具栏 **Slice / Clip** 打开平面工具条：**AXIS X/Y/Z**、**POS** 滑块（显示实际坐标）与 Clip 的 **Invert**。**Slice** 输出每个被切割单元的截面多边形（平面恰好落在面上时只保留一侧单元，避免重复面），按单元场值着色并加轻微光照；**Clip** 输出保留侧的原始边界面被平面裁剪后的多边形 + 平面截面，隐藏的边界同样生效。2D 与 3D、普通/Shape only/Wireframe 均可用；图例显示 `SLICE/CLIP 轴 = 位置`，Invert 时追加 `inverted`。仅在激活场时可用，几何按轴/位置重建，切换时间/分量只重新着色。
- **Plot over Time**：工具栏 **Plot** 打开非模态 `OFPlotDialog`（`ofplotdialog.*`，纯 Qt Widgets 自绘）：对当前场/分量遍历全部时间目录，计算每时刻的 **Min / Mean / Max** 曲线（1/2/5 自动刻度、网格、图例、时间轴）；在场景中**点击网格**即可放置探针（取最近可见边界面的 owner 单元，显示十字标记与 `probe · cell N` 标签），对话框追加 **Probe (cell N)** 曲线并更新副标题；**Export CSV…** 写出 `# field/title/subtitle` 注释与 `time,Min,Mean,Max,Probe` 列。切换场/分量时关闭对话框（避免陈旧数据），关闭后清除探针。
- **场动画导出**：FIELD 条 **Animation…** 打开导出对话框：格式 **Animated GIF** 或 **PNG frame sequence**、逐帧延迟（GIF，默认 250 ms）、GIF 宽度（默认 960 px，不放大）、是否循环、输出路径。导出时暂隐场工具条/边界列表，逐帧加载时间目录并捕获场景（HUD、图例、标记都在画面中），带进度与取消，完成后恢复原时间与工具条。GIF 由新增的无外部依赖编码器 `OFGifWriter`（`ofgifwriter.*`）生成：GIF89a、每帧 256 色中位切分局部调色板、9→12 位 LZW（表满重置）、NETSCAPE2.0 循环、`QSaveFile` 原子写；PNG 序列命名 `<name>_0001.png …`。实测 4 进程 damBreak 的 alpha.water 导出 3 帧 960×558 GIF（250 ms、循环、245 KB，Pillow 解码 3 帧/时长 250/loop 0、抽帧检查正常）；cavity3D 的 U 模长导出 6 张 1494×869 PNG。
- 状态栏优先显示场景的合并网格统计（`parallel ×4`）；并行算例打开时不再显示根目录的陈旧时间。

### 版本与文档

- 版本号 3.6.0（`OpenFOAMGUI.pro`、程序版本、关于框、场景版本角标、`debian/changelog`、`build-deb.sh`）。
- 新增验证截图：`field_parallel.png`、`field_slice.png`、`field_clip.png`、`field_clip_invert.png`、`plot_over_time.png`、`plot_probe_marker.png`、`field_animation_frame.png`、`editor_settings.png`、`editor_bc_settings.png`；重拍 `mesh_workspace.png`、`boundary_panel.png`、`shape_view.png`、`field_view.png`、`field_vector.png`、`field_component.png`、`editor_completion.png`。
- 新增测试/预览：`tests/gif_writer_check/`（GIF 编码器 129 项 C++ + 320 项 Pillow 检查）、`tests/plot_preview/`（42 项自测与截图）、`tests/validate_intellisense_settings.py`、`tests/editor_preview` 参数化。
- 限制：Slice/Clip 仅支持轴对齐平面与凸单元近似（截面按单元场值着色，不做单元间插值）；不提供等值面、流线、体渲染与 boundaryField 取样；并行读取仅 ASCII polyMesh/场，要求各 processor 同一时刻都有该场；GIF 无抖动/透明、每帧独立调色板；Plot 为快照式（打开后不随时间/场自动重算），探针取点击处最近可见边界面的 owner 单元。真实求解仍为 WSL OpenFOAM v2206（本机无 v2606 可执行文件）；v3.6 未重新跑完整 Run Workflow，仅验证了既有结果的时间播放、并行读取与导出。

---

## 2027-01-01 — v3.5.0 物理场可视化、VS Code 式体验与精简顶部

### Mesh Scene：像 ParaView 一样查看 OpenFOAM 物理场

- 新增 `OFFieldReader`：扫描算例的时间目录，识别所有 ASCII `volScalarField` / `volVectorField`，读取 `internalField` 的 uniform 与非 uniform（`List<scalar>` / `List<vector>`）值；二进制场给出 `foamFormatConvert -ascii` 提示并跳过。`OFMeshReader` 现在完整读取 `owner`，用于把每个边界面的颜色映射到相邻单元的值。
- Mesh Scene 左上新增 **FIELD / TIME / COMP** 控制条：`FIELD` 列出 `alpha.water`、`p_rgh`、`p`、`U`、`k`、`epsilon`、`nut`、`nuTilda` 等场（0.orig 与 0 均可识别）；`TIME` 按该场实际存在的时间目录升序排列，默认最新时间；向量场 `U` 提供 **Magnitude / X / Y / Z**。选择场后自动采用 ParaView 默认 **Cool to Warm** 色带；图例显示场名、分量、时间、最小/最大值与刻度；`None — patch colours` 恢复边界着色。2D 单层网格首次选场时自动切到 +Z 正视图，可继续拖动/缩放/Fit view。
- 场着色覆盖普通、Shape only 与 Wireframe：普通模式保留很淡的网格线，Shape only 关闭网格线与地面网格（纯热图），Wireframe 用色带颜色画边；隐藏的边界仍会从场视图中排除；Boundary 面板可继续用于隔离边界。`paintLegend` 在场模式下隐藏旧 patch 图例，由色带图例替代。
- 场选择在刷新/运行完成后保留（按场名重新选中并跳到最新时间）。
- 新增随包示例 `examples/damBreak`：基于 `tutorials/multiphase/interFoam/RAS/damBreak/damBreak`，在 WSL 用真实 OpenFOAM v2206 执行 `blockMesh → setFields → interFoam` 到 t = 0.5 s（writeInterval 0.05，ASCII），带 0.05…0.5 时间目录与日志，用于直接查看 alpha.water / p_rgh / U 等物理场；原始教程路径（仅 0.orig）保持不动，运行其 Allrun 后同样可看场。

### 更接近 Windows Terminal 的 Console

- 点击 Console **任意位置**（日志区、标题栏、输入栏空白处、背景）都会把焦点切到命令行，可直接打字；日志区左键点击被终端式接管，**Shift+拖动** 仍可选择复制日志；命令运行时输入框禁用，日志保持选择行为。
- Console 的 Run / Stop / Save / Clear 等按钮不再抢焦点，点击后（除隐藏外）焦点回到命令行；配合上一版“控制台命令结束后自动聚焦”，实现连续输入。

### Boundaries：整行点击

- 边界列表的每一行改成可点击的 `BoundaryRow`：点击颜色点、名称、类型/面数或任意空白处即可切换该 patch 的显示/隐藏；复选框仍是真正的可访问 Toggle 控件（UIA/键盘可用），鼠标事件穿透到行。行悬停高亮、手型光标。

### VS Code 式编辑器补全与文件树

- 词库生成器改为分键/值输出（`files: {key: {keys, values}}`、`global: {keys, values}`），同步重生成 `openfoam_intellisense.json`（59 个文件键、713 个共享词，111,691 bytes）。`OFIntellisense` 新增 `suggestionsForFile()`，返回带 `key / value / directive / variable` 类型的建议。
- `CodeEditor` 补全弹窗重做为 VS Code Light+ 风格：左侧 15px 彩色类型块（K / = / # / $ / C++ / OpenFOAM 等）、等宽字体的建议词并将已输入前缀高亮为蓝色粗体、右侧灰色类型名（Key / Value / Directive / Variable / C++ / Python / Header / OpenFOAM）；选中行浅蓝圆角卡片、悬停反馈；弹窗按最长匹配宽度自适应（360–620 px），最多显示 12 项。C++ `#include` 头文件补全同样使用新卡片。
- 修复 `OFHighlighter` 数字正则中未配对的括号（原来会产生 `called on an invalid QRegularExpression` 警告并影响 `uniform 0.5` 之类数值的高亮）。
- Files 树重做为 VS Code 风格：objectName `WbFileTree`，23 px 紧凑行、圆角悬停/选中、细 chevron 展开箭头；按 OpenFOAM 文件角色着色图标——场文件（蓝色水滴，`U`、`p`、`p_rgh`、`alpha.*` 等）、字典（`controlDict`、`fvSchemes`、`blockMeshDict`、`*Properties` 等）、polyMesh 文件（紫色网格）、Allrun/Allclean 脚本（绿色 `>_`）、`.foam`（橙色波浪）、代码/文本/日志；根目录与 0/、constant/、system/ 自动展开，0.orig 与数字时间目录默认折叠；Enter 或双击打开文件。

### 顶部精简、新图标与整体界面

- **移除 46 px 深色品牌标题栏**；顶部只保留 36 px 的 Ribbon 标签条。算例名（带文件夹图标，tooltip 显示完整路径）、运行时状态胶囊、Search 按钮移到标签条右侧；原品牌、2606 徽章、帮助按钮从顶部移除（About 仍在 VIEW › About 和命令面板）。工作台整体上移约 46 px，观感更接近 STAR-CCM+ 的“标题栏 + 功能区”结构。
- 新图标 `src/icons/openfoam-workbench.svg`：蓝色渐变圆角方块 + 白色等轴测网格立方体 + 立方体内液面/波浪 + 琥珀色液滴，表达 OpenFOAM 网格与多相流。由 `tests/icon_preview` 渲染 PNG，`src/bychen.ico` 更新为 16/24/32/48/64/128/256 多尺寸 ICO；Windows 标题栏、任务栏、About 与 New Case 对话框使用新图标；`logoMarkup()` 直接读取该 SVG 资源。
- 顶部运行时胶囊改为浅色工作台风格（绿/橙/蓝状态）；Search 按钮、算例名与标签栏统一浅色。
- `docs/images` 更新：welcome、mesh_workspace、shape_view、boundary_panel、console_completion、command_reference、files_tree、field_view、field_vector、field_component、editor_completion、app_icon。

### 版本、验证与文档

- 版本升至 **3.5.0**（main、.pro、启动日志、状态栏、关于、欢迎页、Windows 资源 3.5.0.0、Debian 打包元数据）。
- Release 构建无错误/警告（44 个对象）。真实 WSL OpenFOAM v2206：打开 `release/examples/damBreak`，选择 `alpha.water`（t=0.5）、`U → Magnitude`（t=0.15）、`U → X`，均正确显示色带、图例、时间与分量；边界行点击、Shape only 场模式、Console 任意位置点击输入、文件树 Enter 打开、编辑器 `write → Tab → writeControl` 均实测通过。
- 原始教程 `D:\7.Harness\OpenFOAMGUI\OpenFOAM-v2606\tutorials\multiphase\interFoam\RAS\damBreak\damBreak` 未改动；新增示例 `examples/damBreak` 由其复制并运行得到结果；`examples/damBreak/README.md` 说明来源、运行方式与限制。

---

## 2027-01-01 — v3.4.0 边界可视、智能补全与更快控制台

### Mesh Scene：像 ParaView 一样查看边界与网格尺寸

- 新增 **Boundaries** 边界可见性列表（右下角）：每个 patch 一行，含颜色圆点、复选框、patch 名称、类型和面数；**All / None** 批量显示/隐藏，标题显示 “2 / 3 shown”。隐藏的 patch 会同时从着色网格、线框和 Shape only 视图中移除（含 empty/frontAndBack 的凸包面板），HUD 相应显示 “2 of 3 patches”。
- 关闭列表后保留紧凑彩色图例，但只列出当前可见的 patch；`Boundaries` 按钮控制列表开合。
- 新增 **Dimensions** 开关与 HUD 第三行：`Domain size dx × dy × dz · Volume dx·dy·dz`，取自 polyMesh 包围盒；明确是无单位的域尺寸而非单元尺寸。
- 工具栏扩展为 **Fit view · Boundaries · Dimensions · Shape only · Wireframe · Export PNG**（窄窗口自动缩写）。隐藏集在重新载入网格时清空，与 Shape/Wireframe 切换不冲突。

### 编辑器自动提示（vscode-openfoam 关键词）

- 新增 `tools/generate_openfoam_intellisense.py`，从随附 `vscode-openfoam/data/keywords`（OpenFOAM-v2606 教程与源码提取）生成 `src/data/openfoam_intellisense.json`：**59 个文件键、713 个共享词**，约 110 KB，内嵌到 Qt 资源中。
- 新增 `OFIntellisense`：按文件名匹配专属词（`U`、`p`、`T`、`k`、`epsilon`、`omega`、`nut`、`alphat`、`alpha.*`、`controlDict`、`fvSchemes`、`fvSolution`、`blockMeshDict`、`snappyHexMeshDict`、`transportProperties`、`turbulenceProperties`、`decomposeParDict` 等 59 个），再接共享词与 essentials；`U.air` 回退到 `U`，`alpha.water` 精确优先。
- `CodeEditor` 在 OpenFOAM/未知文件中输入 1 个字符即自动弹出补全（`MatchStartsWith`），文件专属词在前；Tab/Enter 接受、Esc 关闭、`Ctrl+Space` 手动触发；`//` 行注释内不弹；标识符包含 `#`、`$`、`.`、`-`，支持 `#include` 等指令/变量补全。
- `LanguageDetector` 将 `0/`、数字时间目录、`constant/`、`system/` 下新建或空文件直接识别为 OpenFOAM（若内容明显是 Bash/Python/C++ 仍按对应语言处理），保证新增内容时立刻高亮和自动提示。

### 控制台 Tab 补全与响应速度

- Console 命令输入支持终端式 **Tab** 补全：命令位置补全 69 条命令（工具、经典求解器、Allrun 助手、Shell 内置）；`-` 补全该命令与通用 OpenFOAM 选项并附说明；`-case`/`-dict`/`-time`/`cd` 与普通参数补全当前算例文件/目录（支持 `0/U`、`constant/`、`../` 等相对路径）；`mpirun`/`runApplication`/`runParallel`/`foamJob` 后提示应用名。
- 唯一候选立即插入并补空格（目录补 `/`）；多候选先补最长公共前缀，再显示带类型色点、等宽命令名和灰色说明的窗口。Tab / Shift+Tab / ↑ / ↓ 循环并实时预览输入，Enter 接受并运行，Esc 关闭，鼠标点击可插入；输入、粘贴、删除自动收起。候选窗口作为主窗口子覆盖层，不被压扁的控制台裁切。
- 通过控制台启动的命令结束后，工作台恢复焦点到命令行（窗口仍激活且用户未在别处编辑时），可连续输入下一条命令而无需再次点击。
- 新增 **WSL 保活**：配置了运行时的应用启动、运行环境变化或开始运行时，`WbRuntime::warmUp()` 在 WSL 内启动空闲 `bash --noprofile --norc`，保持发行版热态；随应用退出而结束，不运行求解器。`toRuntimePathForConfig` 对盘符绝对路径直接映射 `/mnt/<drive>/...`，不再为每条命令额外调用 `wslpath`。本机实测冷启动 `wsl.exe` 8.9–12.3 s，热态 runner 0.65–0.69 s，交互 `echo` 往返约 1 s；确认保活 bash 在运行、退出后消失。

### 命令参考与命令面板

- 新增 `WbCommandReference`（69 条）与 **OpenFOAM Command Reference** 对话框：按 Mesh / Parallel / Solver / Post / Utility / Script / Shell 分组，三列（Command / Usage / Description），实时多词搜索、分类计数 **2 of 69 commands**、空结果提示、工具栏/双击/Enter 插入控制台。
- 入口：**VIEW › Tools › Reference**、**RUN › Session › Reference**、命令面板 **OpenFOAM Command Reference…**；插入后自动展开控制台、填入 `command ` 并聚焦输入框。
- 控制台 Tab 补全和参考对话框共用同一目录；`optionsFor()` 对 Shell 内置命令不再附加 OpenFOAM 通用选项。

### 版本、验证与文档

- 版本升至 **3.4.0**（main、.pro、启动日志、状态栏、关于、欢迎页、Windows 资源元数据、Debian 打包元数据）。
- 重新构建 release：无编译错误/警告；`release/OpenFOAMGUI.exe` 2,066,944 bytes，Windows 资源 `FileVersion 3.4.0.0`；43 个对象。
- 在最终 release 构建上用真实 WSL OpenFOAM v2206 验证：示例 `checkMesh` 经控制台 Tab 补全运行并输出 `Mesh OK`；`echo` 连续命令无需重新点击；`foamListTimes` 真实运行；边界列表逐项隐藏/All/None、HUD 与图例联动、Dimensions 开关、Shape only 联动、命令参考搜索/插入、控制台命令/选项/目录/文件补全与候选循环均正常；编辑器 `writeC` 自动提示后经 Tab 接受为 `writeControl`（未保存）。
- 更新/新增截图：welcome、mesh_workspace、shape_view、boundary_panel、console_completion、command_reference。

---

## 2027-01-01 — v3.3.0 空间优先布局：可折叠功能区、统一左侧面板、按需控制台

### 顶部压缩与可折叠功能区

- 顶部标题栏从 54 px 压缩到 46 px；Ribbon 命令区默认收起，只保留 36 px 标签栏（FILE…VIEW）与右侧 **Commands** 按钮，顶部总高度约 82 px。
- 点击任一标签展开对应命令页；点击 **Hide** 或再次点击当前标签收起；执行任意功能区命令后自动收起，把纵向空间还给场景/编辑器。
- 功能区 7 页与命令集合保持 3.2 的划分（PHYSICS 含 Models & numerics / Boundaries & fields，RUN 等）；无移动端菜单或旧向导回退。

### 右侧设置迁移到左侧，移除常驻右栏

- 移除常驻右侧 Properties / Run Setup 面板与右侧标签条、齿轮入口；中心区域改为「左侧栏 + 场景/编辑器」两栏。
- 左侧 `WbSimulationTree` 扩展为 5 个标签：**Simulation / Files / Runtime / Setup / Properties**，默认宽度 380 px（340–560 px 可调）；Runtime / Setup / Properties 模式隐藏过滤框与新建/刷新按钮，eyebrow 显示当前页名。
- **RUN › Run Setup**、**VIEW › Run Setup**、命令面板 Run Setup、属性动作 run setup、运行前置检查（未选步骤/未分解/应用设置后）全部切到左侧 Setup 页。
- **VIEW › Properties** 及 Mesh Info / Regions / Fields / Latest Results 等 inspect 命令切到左侧 Properties 页；点击树节点仍会刷新 Properties 内容，但不会把树替换掉。
- 移除 `WbRunPanel` 与 `WbInspector` 在右栏的宿主逻辑、`buildRightPanel()`、`setRightTab()`、`showRightPanel()` 及相关成员；`showRunSetupPage()` / `showPropertiesPage()` 统一入口。
- 外层 QSplitter 改为 2 个面板，默认 380 / 其余；恢复布局只接受新的两段尺寸，旧三段尺寸自动回退默认。`resetLayout()` 恢复：左侧栏 Simulation、功能区收起、控制台隐藏。

### 控制台按需显示

- 控制台默认隐藏，场景/编辑器获得完整高度；状态栏新增 **Console** 开关（带选中态），`Ctrl+`` 与 RUN/VIEW › Output 仍可用。
- 启动任意命令（Run Solver / Run Workflow / 单命令 / 控制台命令）时自动展开控制台并同步开关状态；控制台头部箭头/状态栏开关/Ctrl+` 均可收起。
- 控制台显示时高度约 204 px；收起后中心垂直分割回到全高。

### Mesh Scene 仅看整体形状

- 工具栏新增 **Shape only / Show mesh**；Shape-only 模式隐藏逐单元网格线、深色描边和地面网格，empty/frontAndBack 补丁合并为平滑的屏幕空间凸包面板，仅保留整体补丁形状与图例。
- `Wireframe` 与 Shape-only 互斥；`Show mesh` 恢复完整网格；刷新算例/重新载入网格时回到标准网格模式。

### 版本、验证与文档

- 版本升至 **3.3.0**（main、.pro、窗口/状态栏/关于/欢迎页、Windows 资源元数据、Debian 打包元数据、CHANGELOG）。
- 在 WSL 真实 OpenFOAM v2206 上复测：自动连接、真实 `blockMesh`、`checkMesh`、`checkMesh → icoFoam` 工作流（t = 0.5 s）、自动展开控制台及新布局下 Setup/Properties/Runtime 入口全部正常。
- 重新截取 3.3 布局截图：welcome、mesh_workspace、shape_view、physics_editor、runtime_panel、run_setup、run_workflow、no_mesh；README/README_CN 与 docs 全部更新为左侧五标签 + 可折叠功能区 + 可选控制台描述。

---

## 2027-01-01 — v3.2.0 WSL 自动识别、左侧运行时设置与界面精简

### WSL 自动识别

- Windows 下直接通过 `wsl.exe` 执行 OpenFOAM 命令，无需手动打开 WSL 终端。
- 首次启动在后台线程自动扫描 WSL 发行版与 OpenFOAM bashrc：依次检查 `/opt/openfoam2606`、`/usr/lib/openfoam/openfoam2606`、`~/OpenFOAM/OpenFOAM-v2606`、`~/OpenFOAM/openfoam2606`、`/opt/openfoam*`、`/usr/lib/openfoam/*`、`~/OpenFOAM/OpenFOAM-v*`；优先 v2606，同时接受其他已安装且带经典求解器的 OpenFOAM。
- 自动探测改为临时脚本 + 非登录 bash，避免 `wsl.exe` 重解析 `bash -c` 循环以及登录 profile 卡顿；bashrc 扫描超时 20 s、环境验证 30 s，冷启动 WSL 约 10–20 s，不阻塞界面。
- 探测到 `blockMesh` 才保存为已配置；已保存且验证过的环境下次启动直接复用；失败时保留旧连接并显示错误。
- 用真实 WSL OpenFOAM v2206 验证：首次启动自动连接；真实 `blockMesh`、`checkMesh` 与 `checkMesh → icoFoam` 工作流全部运行成功（推进到 t = 0.5 s）。

### 运行时设置移至左侧

- 新增左侧第三标签 **Runtime** 与 `WbRuntimePanel`：状态卡、WSL 发行版、OpenFOAM bashrc、显示名称、**Auto-detect**、**Test & apply**。
- 删除模态 `WbSettingsDialog`。标题栏运行时徽章、File › Runtime、右侧齿轮、Run Setup 的 Configure、命令面板全部改为切到左侧 Runtime 标签。
- 启动时无配置则自动探测，徽章显示 Checking WSL… / OpenFOAM 版本 / OpenFOAM not detected；探测期间 Run Setup 运行时条同步显示蓝色进行中状态。
- 左侧栏改为 Simulation / Files / Runtime 三个无图标标签，默认宽度 320 px（右侧 360 px）；Runtime 模式隐藏过滤框与新建/刷新按钮，并显示 RUNTIME SETTINGS。

### 界面精简与“打开已有算例”优先

- Ribbon 从 8 页精简为 7 页：REGIONS 并入 PHYSICS（Models & numerics + Boundaries & fields），SOLVE 更名为 RUN；GEOMETRY 移除重复的字典组与 Start 组，只保留 Mesh Dict / Control Dict / Case Files。
- FILE 的 CASE 组改为 **Open Case → New Case → Sample Case**。无算例时的欢迎页、属性面板 Quick actions 均以 **Open case** 为主按钮，New case 为次级；欢迎页描述改为通用 “Open an existing OpenFOAM case…”。
- 清理所有空状态/提示文案：树与属性面板使用 “No case open / Open an OpenFOAM case…”，Run 空预览改为 “Open a case to configure a run.”，状态栏、标题栏、示例未找到提示均不再劝用户新建算例。
- 打开已有算例后功能区自动切到 MESH，界面不再出现新建/创建算例的提示；新建仍作为 FILE/次级按钮与 Ctrl+N 命令保留。

### 编辑器配色重做

- OpenFOAM 高亮改为柔和色板：字典键蓝 `#2E5FA3`、类型青绿 `#0E7490`、BC 类型 `#0F766E`、字符串陶土棕 `#A3452B`、数字琥珀 `#A16207`、注释板岩灰 `#7C8A9B` 斜体、FoamFile 键与指令紫 `#6D4AA8`、dimensions 赭黄 `#8A6200`；Bold 改为 DemiBold / Medium。
- C++ / Bash / Python / JSON / CMake 同步到同一色系，移除纯蓝、纯紫、纯绿、纯红等刺眼颜色。
- 当前行 `#F4F8FD`、括号匹配 `#D9E8FF`；行号区 `#FAFBFD`、当前行号高亮加底色、右侧 1px 分隔线；补全弹窗改为白底、圆角、浅蓝选中并跟随主题等宽字体。

### 版本与文档

- 版本升至 **3.2.0**（main、.pro、窗口/状态栏/关于/欢迎页、Windows 资源元数据、Debian 打包元数据、CHANGELOG）。
- README / README_CN、docs/index、workbench、build、changelog、verification 全部更新；新增左侧 Runtime、Physics 编辑器、真实运行工作流等 3.2 截图，删除已不存在的旧对话框/Regions 页截图。
- 重新生成命令面板离屏截图；验证模板与示例静态校验通过。

---

## 2027-01-01 — v3.1.0 彻底移除旧版界面

### 旧界面源码与入口全面清除

- 删除旧主窗口 `mainwindow.*`（v2.0.5 界面）、Classic IDE 菜单/代码路径及对应 `m_classicWindow` 状态。
- 删除旧算例浏览器、文件查看器、BC Studio（`bcpanel.*`/`bctypedatabase.*`）、湍流面板（`turbulencepanel.*`/`turbulencemodeldatabase.*`）、`schemespanel.*`、`snappypanel.*`、`dictpanel.*`、`externaltools.*`、`ofparser.*`。
- 删除旧面板数据资源 `src/data/bc_types.json`、`src/data/turbulence_models.json` 及 `resources.qrc` 条目。
- `OpenFOAMGUI.pro` 仅保留新工作台与共享核心（代码编辑器、高亮、语言检测、polyMesh 读取、边界同步）；移除失效的旧 `check` 目标。
- `src/` 不再存在旧界面面板、Classic IDE 或向导入口；运行时只创建一个 `WorkbenchWindow`。

### 新工作台内的替代方式

- Physics 页移除 Turbulence / Discretisation / Solution 向导，改为直接打开 `constant/turbulenceProperties`、`constant/transportProperties`、`system/fvSchemes`、`system/fvSolution`。
- Regions 页与属性面板移除 BC Studio，改为直接编辑 `0/U` / `0/p`；保留边界补丁读取、字段查看与 Sync Patches。
- 属性面板中所有 `wizard:*` 动作替换为 `open:*` 编辑器动作；命令面板移除 Classic IDE 条目。
- 保留并继续使用共享核心：多标签代码编辑器（OpenFOAM 高亮/补全/查找替换）、ASCII polyMesh 三维场景、边界名称同步。

### 版本与文档

- 版本升至 **3.1.0**（窗口/状态栏/关于/资源元数据保持一致），重新部署 Qt 6.10.3 运行时。
- README、`docs/workbench.md`、`docs/index.md`、`docs/build.md`、`docs/verification.md` 全部改为 legacy-free 描述；删除描述旧界面的 `docs/features.md`、`docs/usage.md`、`docs/structure.md`、`docs/changelog.md`。
- 重新截取 3.1 工作台截图；重新生成无 Classic IDE 的命令面板截图；补充旧界面移除验证记录。
- Debian 打包元数据更新为 3.1.0 与新工作台描述。

---

## 2027-01-01 — v3.0.0 OpenFOAM Workbench 2606

### 新界面（默认入口）

- 参考 Simcenter STAR-CCM+ 重做默认界面：顶部功能区分组（FILE / GEOMETRY / MESH / PHYSICS / REGIONS / SOLVE / RESULTS / VIEW）、左侧仿真树/文件浏览器、中央三维网格场景、右侧属性/Run Setup、底部输出控制台、状态栏。
- 新增 `WorkbenchWindow` 及 `wb*` 组件；旧 v2.0.5 界面保留为 **File › Classic IDE**，所有旧面板继续参与编译。
- 界面主题集中到 `wbtheme.*`（配色、SVG 图标、作用域 QSS）；工作台使用自适应窗口尺寸和紧凑仿真树。

### 前处理

- New Case 模板对话框：Lid-driven cavity（随附 v2606 icoFoam 教程）、Plane channel（simpleFoam 稳态层流）、Blank skeleton；模板经 Qt 资源嵌入。
- 内置带 ASCII polyMesh 的 `examples/lidDrivenCavity` 示例（400 cells / 1,640 faces / 3 patches）。
- 真实 polyMesh 三维场景：边界补丁透视渲染、深度排序、光照、empty 幽灵面、轨道旋转/缩放/平移、线框切换、视图立方体、坐标轴、patch 图例与截图。
- 属性面板按树节点上下文显示；Regions 可读取 `0/U`、`0/p` 补丁的 BC 类型；支持 BC Studio/湍流/离散/求解器旧向导桥接。
- 仿真树默认展开主工作流分组，Regions/Fields 详情按需展开；Files 模式可浏览并打开全部算例文件。

### 命令与运行

- 新增 OpenFOAM v2606（ESI）命令/求解器目录：13 个实用命令 + 16 个经典求解器；明确不提供该发行版不存在的 `foamRun`。
- Run Setup：求解器与并行核数、时间控制、工作流步骤、命令预览；**Apply to dictionaries** 显式写回 `controlDict`/`decomposeParDict`。
- Run Solver / Run Workflow / Stop：分步队列（blockMesh → checkMesh → decomposePar → solver → reconstructPar → postProcess）、实时日志与进度、进程组终止；未应用设置时提示应用。
- 底部控制台支持任意命令输入、历史、彩色日志、进度/计时、清空、保存日志和停止。
- 运行时：WSL2 与本地 bash；bashrc 自动探测；30 s 冷启动探测超时；验证通过才保存；“Detect runtime”不再在启动时阻塞首屏。

### 验证与文档

- 用 WSL mock 测试运行时验证：示例网格渲染、无网格 → blockMesh → 网格场景、checkMesh/icoFoam 工作流、控制台 `sleep 25` 启动与停止、运行时探测、New Case 生成 8 个文件。
- 新增 `tools/validate_case_templates.py`、`tools/generate_polymesh.py`、`tests/mock-openfoam/`、`tests/ui_preview/`。
- 新增 README、`docs/workbench.md`、`docs/verification.md` 与 `docs/images/` 截图；记录真实 OpenFOAM 求解器未在本机验证的限制。

---

## 2026-05-06

### 欢迎页面关闭修复

**问题**：启动后 Welcome 标签页无法关闭。`setTabsClosable(true)` 使 Welcome 标签页（QLabel）也出现关闭按钮，但点击关闭后立即重建，形成"弹回循环"。同时，许多编辑器操作在 Welcome 标签页激活时静默失败。

**修复**（`src/mainwindow.cpp`）：
- Welcome 标签页的关闭按钮正常显示，点击 × 或 Ctrl+W 可正常关闭
- 关闭 Welcome 后不再自动重建，标签区域为空
- 无编辑器时触发的操作（Save、Find、Undo、Redo、Comment）在状态栏给出提示消息
- `onCloseTab` 中去除 QLabel 拦截逻辑，去除 `count() == 0` 时自动重建逻辑

---

### 工具栏精简与菜单重组

**问题**：工具栏按钮过多，File 和 Case 菜单有重复功能项。

**修复**（`src/mainwindow.cpp`）：

| 操作 | 之前位置 | 之后位置 |
|------|---------|---------|
| Clean Time Dirs | Toolbar | 移除 |
| Undo / Redo | Toolbar | 保留在 Edit 菜单 |
| Find / Comment | Toolbar | 保留在 Edit 菜单 |
| Refresh Case | Toolbar | 移除 |
| Save All | Toolbar | Edit 菜单 |
| Open Case | File + Case | 仅 Case |
| Close Case | File + Case | 仅 Case |

**最终 Toolbar**：`Open Case · Close Case | Save | New File · New Folder · Delete | BC Panel · Terminal · ParaView`

**最终菜单结构**：
```
File             Edit            Case
────             ────            ────
Recent Cases >   Undo            Open Case       Ctrl+O
──────────────── Redo            Close Case      Ctrl+Shift+W
Save     Ctrl+S  ────────        ────────────
Save As          Find    Ctrl+F  New File        Ctrl+N
Save All         Comment Ctrl+/  New Folder      Ctrl+Shift+N
────────────────                  Delete          Del
Close Tab Ctrl+W                  Clean Time Dirs
────────────────                  Sync Boundaries
Exit     Ctrl+Q                   ────────────
                                  ParaView
                                  ParaView Path...
                                  ────────────
                                  Refresh Case    F5
```

---

### Close Case 功能修复（3 次迭代）

**问题 1**：工具栏和右键"Close Case"无法关闭算例。

**根因**：
- `onCloseCase` 用 `findChild<QTreeWidgetItem*>()` 定位树控件，不靠谱
- `closeCase` 仅搜索顶层节点，嵌套 subcase 项无法被找到

**修复 1**（`src/mainwindow.cpp`）：
- `onCloseCase` 改为直接使用 `m_caseBrowser->tree()`
- 遇到 subcase 时向父级追溯找到 caseroot 再关闭

**修复 2**（`src/casebrowser.cpp`）：
- `closeCase` 改为 `QTreeWidgetItemIterator` 递归搜索全树

**修复 3**（`src/casebrowser.cpp`）：
- 放弃 `findItems("", Qt::MatchContains, 0)` 空字符串 hack
- 放弃 `QTreeWidgetItemIterator`
- 实现纯递归函数 `findItemByPath()`，用 `std::function` 递归遍历，100% 保证找到目标节点
- subcase 项关闭时追溯到父级 caseroot，移除整个顶层算例节点

---

### 一键同步边界（Sync Boundaries）

**功能**：`Case → Sync Boundaries` 将 `blockMeshDict` 边界 patch 名称一键同步到 `0/` 文件夹所有场文件的 `boundaryField` 中。

**实现**（`src/mainwindow.cpp`）：
- 解析 `system/blockMeshDict`（或 `constant/polyMesh/blockMeshDict`）的 `boundary (...)` 块
- 使用**括号深度计数**（非正则）解析，正确处理嵌套括号
- 提取 patch 名称和类型（patch, wall, empty, symmetry 等）
- 定位第一个时间目录（`0/` 或 `0.orig/`）
- 遍历每个场文件，解析 `boundaryField { ... }` 块（同样深度计数）
- 对缺失的 patch 追加条目，分配智能默认 BC

**智能默认 BC 分配规则**：

| Patch 类型 | 场 | 默认 BC |
|-----------|-----|---------|
| wall | U, v | `noSlip` |
| wall | p, p_rgh | `fixedFluxPressure` |
| wall | k | `kqRWallFunction` |
| wall | epsilon | `epsilonWallFunction` |
| wall | omega | `omegaWallFunction` |
| wall | nut, alphat | `nutkWallFunction` |
| wall | T, 其他标量 | `zeroGradient` |
| empty | 任意 | `empty` |
| symmetry | 任意 | `symmetry` |
| wedge | 任意 | `wedge` |
| cyclic | 任意 | `cyclic` |
| patch | 任意 | `zeroGradient` |

**修复**（`src/mainwindow.cpp`）：
- `totalUpdated` 计数器修复：从永远为 0 改为正确返回 `syncBoundariesForCase` 的返回值
- `boundaryField` 解析改用深度计数替代贪婪正则
- patch 名正则增加负向先行断言 `{(?!\s*\|)` 避免误匹配 table 花括号

---

### 标签页改进

**问题 1**：打开文件后标签页标题带有 `[OpenFOAM]` 语言后缀，占用空间且不必要。

**修复**（`src/mainwindow.cpp`）：标签页标题仅显示文件名，移除 `langSuffix` 拼接。

**问题 2**：打开多个文件后只能逐个关闭，缺乏批量关闭能力。

**修复**（`src/mainwindow.cpp`）：
- 右键点击标签页弹出上下文菜单，提供三个选项：
  - **Close Current Tab**（关闭当前文件，Ctrl+W）
  - **Close Other Tabs**（关闭其他文件）
  - **Close All Tabs**（关闭全部文件）
- Welcome 标签页不弹出菜单
- 每个关闭操作触发未保存更改提示
- 从右向左关闭，避免索引偏移

---

### 文档更新

**README.md**：
- BC 面板的完整 RTM 参数表文档
- 100+ BC 类型数据库详细列表
- ParaView 集成说明（路径搜索顺序、配置方法、下载地址）
- 编译方法详细说明（前置条件、.pro 配置、命令行/Qt Creator 编译、编译器/链接器参数）
- Sync Boundaries 功能完整说明

**README_CN.md**（新增）：
- 英文 README 的完整中文翻译
- 全部功能表格和描述均已中文化

**CHANGELOG.md**（本文件，新增）：
- 记录项目所有修改日记

---

### 图片、PDF 和 Office 文档查看支持

**功能**：在算例浏览器中双击图片、PDF、Word、Excel 文件时，以适当的方式查看。

**文件类型处理策略**（`src/mainwindow.cpp` — `openFileInTab`）：

| 文件类型 | 扩展名 | 查看方式 |
|---------|--------|---------|
| **光栅图片** | PNG, JPG, JPEG, BMP, GIF, WebP, ICO | QScrollArea + QLabel(QPixmap) 原生显示 |
| **EPS 矢量图** | EPS, EPSF, PS | QPixmap → Ghostscript 渲染 → 系统默认程序（三级回退） |
| **矢量图片** | SVG | QSvgWidget 矢量渲染 |
| **PDF** | PDF | 自动用系统默认程序打开；标签页显示信息卡片 + 手动打开按钮 |
| **Word** | DOC, DOCX | 自动用系统默认程序打开 |
| **Excel** | XLS, XLSX | 自动用系统默认程序打开 |
| **PowerPoint** | PPT, PPTX | 自动用系统默认程序打开 |

**技术细节**：
- SVG 支持需要 Qt6SvgWidgets 模块（`QT += svgwidgets`）
- QtPdf 模块未安装，PDF 通过 `QDesktopServices::openUrl` 调用系统关联程序
- 图片标签页不触发编辑器操作（Save、Undo 等，`currentEditor()` 返回 nullptr）
- 关闭图片/文档标签页时不弹出未保存提示

**项目文件变更**：`OpenFOAMGUI.pro` 新增 `svgwidgets` 模块。

---

### EPS 图片查看支持

**功能**：支持 EPS（Encapsulated PostScript）矢量图的原生查看。

**三级渲染回退策略**（`src/mainwindow.cpp`）：

| 优先级 | 方法 | 说明 |
|--------|------|------|
| 1 | QPixmap 直接加载 | 部分平台/插件可原生读取 |
| 2 | Ghostscript 渲染 | 自动搜索 `gswin64c`/`gs`，将 EPS 转为临时 PNG |
| 3 | 系统默认程序 | 所有渲染器不可用时外部打开 |

Ghostscript 搜索路径包括 PATH、`C:/Program Files/gs/*/bin/gswin64c.exe` 等常见安装位置。

---

### 编译环境

| 工具 | 版本 | 路径 |
|------|------|------|
| Qt | 6.10.2 MinGW 64-bit | `D:/3.Wpsandother/Qt/setting/6.10.2/mingw_64/` |
| MinGW-w64 | GCC 15.2.0 | `D:/3.Wpsandother/mingw64/` |
| Git | 2.52.0 | `D:/3.Wpsandother/gitForWindow/setting/Git/` |

**编译命令**：
```bash
qmake OpenFOAMGUI.pro
mingw32-make -f Makefile.Release
# 输出：release/OpenFOAMGUI.exe
```
