# 发布版集成日月语言完整开发环境 — 实施方案

> Status: APPROVED（内部 Planner → Architect → Critic 一轮修订后）
> Source: 用户请求「发布版本最终需要集成日月语言完整开发环境」+ 用户四项决策
> Mode: --deliberate（跨三仓库、外部 LLVM 依赖、双平台）
> Iterations: 2 / 3
> Last updated: 2026-12-28

## Requirements summary

发布版本（RyCN WSL 发行版 + Windows 运行时）最终要能提供**日月语言完整开发环境**：写 `.心` → 编译 → 运行 → 跑标准库与符合性测试 → 调试与编辑辅助。用户已定四项边界：

1. 编译器来源：克隆 `swizl/riyue` 并按其自举链构建；
2. 平台：Linux(musl) 与 Windows(PE) **双端同步**；
3. 范围：**完整开发套件**（编译器 + 标准库 + 构建/测试入口 + 调试 + 语法高亮/LSP + 包管理）；
4. 交付：rootfs 内置最小编译器 **且** 另出独立 SDK 包。

## 现状基线（证据）

| 事实 | 证据 |
| --- | --- |
| 日月编译器不在本工作区：独立仓库 `swizl/riyue`（15 MB，C++17，master，2026-12-22 推送） | GitHub API `/repos/swizl/riyue`；本机 `c:\src` 下无 `日月.toml`/`语法规范.md` |
| 语言已有规范与自举源码，非空白项目 | `语法规范.md` 110 KB；`语法/日月.语法`；`自举/解析器.心` 357 KB、`语法_树.心` 539 KB、`发射.心` 108 KB、`编译器.心` 83 KB |
| 标准库已有 42 个模块 | `标准库/`：字符串、数组、JSON、HTTP、并发、正则、包管理、测试框架、编译缓存等 |
| 编译器依赖**自建中文 LLVM 23**（Windows `llvm-build` / Linux `llvm-build-linux`） | `riyue/Makefile:1-5,8-23` |
| 现有 `build.sh` 是 Windows/MSYS2 专用（硬编码 `/d/src/riyue`、`-lpsapi`、`MSYS2_ARG_CONV_EXCL`） | `riyue/build.sh:3-6,11-15` |
| 编译器含前端、LLVM 后端与自有字节码虚拟机 | `编译器/词法器.心`、`编译器/语法分析器.心`、`编译器/代码生成器.心`、`源/虚拟机/*.cpp` |
| Linux LLVM 基线部分具备：`/src/llvm23` 23.0.0git，但 `--targets-built` 仅 X86 | AlpineCN 实测：`llvm-config --version --targets-built` → `23.0.0git X86` |
| 另有 `/src/llvm-build`、`/src/llvm-project` 可复用 | AlpineCN `ls -d` 实测 |
| 日月运行时只有 **Win32 垫片**，Linux 无对应实现 | `rysys/源/日月运行时/垫片/垫片.h:4-11`、`源/文件.心:2`（绑定 `ryrt_shim.dll`） |
| 符合性脚本把编译器当外部黑盒，路径本机不存在 | `rysys/源/日月运行时/工具/运行符合性.sh:10`（`../rylang/riyue/日月.exe`） |
| RyCN 现无任何编译器/构建工具，只有 musl 头与静态库 | `rysys/工具/构建中文根文件系统-wsl.sh:247-272`；`rywsl/工具/验收RyCN.sh:69-74` |
| 发布链现状：rootfs 3.4 MB / 34 项验收 / v0-riyue Release 已发 | 上一轮交付；`rywsl/工具/验收RyCN.sh`、`ryrel` Release |

## Acceptance criteria（全部二值可验证）

- **AC-1** RyCN 内执行 `日月 示例/你好.心 出/你好 && ./出/你好` 退出码 0 且输出符合预期。
- **AC-2** Windows 内用同一 `.心` 源产出 `.exe` 并运行，stdout 与 AC-1 一致。
- **AC-3** 标准库编译矩阵：42/42 模块在两端各自编译通过（首里程碑可先 20 个核心模块，最终补齐 42）。
- **AC-4** 符合性用例双端通过率 100%（用例集版本化，随 SDK 固定 commit）。
- **AC-5** 体积预算：rootfs 压缩后增量 ≤ 8 MB；独立 SDK ≤ 80 MB。
- **AC-6** 可复现：同一 commit 两次独立构建 SDK 的 `sha256` 一致。
- **AC-7** `rywsl/工具/验收RyCN.sh` 项数 ≥ 45 且 `PASS=n FAIL=0`（新增日月自检项）。
- **AC-8** Release `v0-riyue` 更新：新增 SDK 资产与更新后的 rootfs + 校验和。

## RALPLAN-DR

### Principles

1. **单一事实源**：编译器/标准库/语法只来自 `swizl/riyue`，本仓库不派生、不复制语言实现。
2. **种子优先、自举其次**：先用可用种子打通链路，再追求字节级自举；种子版本必须钉 commit。
3. **双端同源**：同一 `.心` 源码与同一标准库；分叉只允许出现在运行时垫片与目标后端。
4. **可复现**：外部 LLVM、种子二进制、SDK 全部钉版 + 校验和；沿用 `SOURCE_DATE_EPOCH` 归一。
5. **增量可验收**：每个阶段独立出可验收产物，不阻塞已发布的 `v0-riyue`。

### Decision drivers

- 端到端可用性（写→编→跑）优先于功能完整度；
- 双端一致性优先于单端性能；
- 复用现有 LLVM 资产（`/src/llvm23`、`/src/llvm-build`）优先于全量重建；
- 维护成本：外部 LLVM 是一次性投入，语言实现不落本仓库。

### Viable options

**Option A（选定）：复用 `/src/llvm23` 建 Linux 基线，先 Linux 后 Windows**
- 思路：在 AlpineCN 内补齐 LLVM dev 安装（头文件 + 组件静态库 + `llvm-config`），克隆 riyue，按 Makefile Linux 分支产出 `日月`（ELF）；打通 RyCN 内闭环后再对齐 Windows。
- 改动/新增：`rysys/工具/构建日月编译器-linux.sh`（新）、`rysys/工具/构建中文根文件系统-wsl.sh`（加 `--with-riyue`）、`rywsl/工具/构建WSL镜像-wsl.sh`（阶段扩展）、`rywsl/工具/验收RyCN.sh`。
- Pros：与现有 RyCN 发布链同源；不依赖本机 D: 盘 MSYS2 环境；Linux 侧可复现性最好。
- Cons：需补 LLVM dev 安装与可能的 AArch64/WASM 目标库；ELF 后端能力待 P0 判定。

**Option B：先在 Windows 用现有 `llvm-build` 打通编译器，再交叉到 Linux**
- 思路：依赖 `riyue/build.sh` 现有 MSYS2 链路产出 `日月.exe`，再用同一源码在 Linux 重编。
- Pros：`build.sh` 与 Makefile Windows 分支已写好，最快看到「能编译」。
- Cons：本机不存在 `D:\src\riyue\rylang` 与 MSYS2 工具链，环境需从零复原；Windows 产物难以进 RyCN 闭环。

**Option C：改用发行版 clang/LLVM，放弃中文 LLVM 一致性**
- 思路：用 AlpineCN 自带 clang 编译 riyue，绕开中文 LLVM 资产。
- Pros：环境最省事，LLVM 版本可控。
- Cons：与「日月 = 中文工具链」定位冲突，且 riyue 代码依赖 23 版 API，跨版本编译风险高；仅作 Option A 的降级路径。

> 三选项均可行，A 的失效条件写进 P0 门：若 `/src/llvm23` 无法补齐 dev 安装且重建 LLVM 超预算，则退 C 并记录差异。

### 架构张力（Architect）

- **体积 vs 开箱即用**：用户要求 rootfs 内置 + 独立 SDK 双形态。张力在「内置多少」——内置全套会把 3.4 MB 镜像推到数十 MB，与 WSL 快速导入目标冲突。取舍：rootfs 只内置 `日月` 可执行文件 + 标准库 + 语法规范（≤8 MB 预算），LLVM 依赖、示例、测试、LSP 全部进 SDK；`日月` 必须**静态链接** LLVM 才能不把 LLVM 带进镜像（这条决定直接约束 P1 的链接方式）。
- **自举 vs 进度**：自举链（种子→`引导`→自举编译器）每次验证成本高。取舍：P1 允许用 C++ 版种子直接作为发布编译器，P3 再补自举一致性；发布物必须记录使用的是种子还是自举产物。
- **双端同步 vs 单一垫片抽象**：Linux 需要新垫片，接口必须与 `垫片/垫片.h` 的符号约定一致，否则标准库 `.心` 层要分叉。取舍：垫片符号名保持 ASCII 且一一对应，禁止在 `.心` 层出现平台分支。

## Implementation steps

### Phase 0 — 摸底与钉版（门禁阶段，不产出交付物）

1. 克隆 `swizl/riyue` 到 `c:\src\wsl\riyue`（与 `rysys`/`rywsl` 平级），记录 commit 到 `rysys/构建清单.txt` 同级的 `riyue.lock`（新文件，内容：commit + 远端 URL） — `rysys/构建清单.txt:1-10` 现有版本记录风格。
2. 判定**种子可用性**：检查 `riyue/编译器/归档/`、`riyue/自举/` 是否有可执行种子；无则确认 `build.sh` 能否在本机重建种子 — `riyue/build.sh:11-15`。
3. 判定**ELF 代码生成能力**：检索 `riyue/源/后端/代码生成器*.cpp`、`riyue/自举/发射.心` 中目标三元组与对象格式处理，给出「已支持 / 需补」结论 — `riyue/自举/发射.心`。
4. 判定 **LLVM dev 完备性**：在 AlpineCN 验证 `/src/llvm23` 是否含 `include/llvm/**`、`lib/cmake/llvm`、`llvm-config --libs core orcjit native`；缺什么补什么（优先 `cmake --install` 补装，其次增量构建） — AlpineCN `/src/llvm23`、`/src/llvm-build`。
5. 产出《P0 基线报告》并给出三个二值结论：种子可用 Y/N、ELF 可用 Y/N、LLVM dev 完备 Y/N。任一为 N 时按下方「风险」表选择降级路径。

**门禁**：三项结论齐备才进入 P1；否则先补基础设施。

### Phase 1 — Linux 最小闭环（RyCN 内能编能跑）

6. 新增 `rysys/工具/构建日月编译器-linux.sh`（BusyBox ash 兼容、LF、ASCII 变量名、无破坏性删除）：
   - 入参：`--riyue SRC`、`--llvm PREFIX`、`--out DIR`、`--jobs N`；
   - 步骤：环境自检 → 编译种子（若需）→ `make` Linux 分支 → `strip` → 产出 `$OUT/日月`；
   - 失败必须打印缺失库/缺失头，不静默跳过 — 参照 `rysys/工具/构建Linux原生栈-wsl.sh:147-161` 的输出约定。
7. 解决**运行期依赖**：`日月` 若动态依赖 glibc/libstdc++，改为静态链接或 musl 目标重编；验收标准 `ldd 日月` 无 not found，且能在 RyCN（musl）内启动 — 约束来自 `rywsl/镜像配置/镜像编译配置.sh:44-50` 的产物路径约定。
8. 扩展 `rysys/工具/构建中文根文件系统-wsl.sh`：
   - 新增 `--with-riyue DIR`；安装 `日月` → `/资源/bin/日月`、标准库 → `/资源/日月/标准库`、语法 → `/资源/日月/语法`、规范 → `/资源/日月/语法规范.md`；
   - 体积断言：`日月` 单文件 ≤ 6 MB，整个增量 ≤ 8 MB（超限即失败）。
9. 扩展 `rywsl/工具/构建WSL镜像-wsl.sh`：新增阶段 `riyue`（复用 P1-6 脚本），并让 `--only rootfs` 可复用已有编译器产物 — `rywsl/工具/构建WSL镜像-wsl.sh:90-133`。
10. 首次闭环验证：干净 import 后在 RyCN 内 `日月 示例/你好.心 出/你好` 并运行 — 对应 AC-1。

### Phase 2 — Linux 运行时垫片与标准库矩阵

11. 新增 Linux 垫片 `rysys/源/日月运行时/垫片/垫片_linux.c`（符号名与 `垫片.h` 一一对应，仅替换 Win32 调用为 Linux 系统调用） — 对照 `源/日月运行时/垫片/垫片.h:4-11`。
12. 编译并安装 `ryrt_shim.so`（Linux 对应物），确保 `源/文件.心:2` 的 `外部 函数` 绑定在 Linux 下可解析；如需按平台二选一，用构建期替换而非 `.心` 源码分支 — 沿用 `工具/中文布局映射.sh` 的构建副本重写策略。
13. 建立**标准库矩阵脚本** `rysys/测试/标准库矩阵.sh`：遍历 `标准库/*.心`，逐模块编译（不运行），输出 `模块|平台|结果` 表；首轮目标 20 个核心模块（字符串/数组/JSON/数学/编码/排序/日期时间/文件/日志/列表/栈/队列/哈希映射/集合/迭代器/正则/并发/网络/CSV/测试框架）。
14. 补齐剩余 22 个模块至 42/42 — 对应 AC-3。

### Phase 3 — Windows 端对齐与自举链

15. 新增 `rysys/工具/构建日月编译器-win.sh`（在 WSL 内用现有中文 LLVM 交叉产出 Windows 版，或复用 `构建运行时-wsl.sh` 的 stage 机制） — `rysys/工具/构建运行时-wsl.sh:7-8,79-85`。
16. 双端一致性测试：同一 `示例/你好.心` 双端编译，stdout 逐字节一致；差异只允许出现在二进制格式 — 对应 AC-2。
17. 自举链复现：`种子 → 引导 → 自举编译器`，记录两个编译器对同一输入产物的等价性（先功能等价，再争取字节一致） — `riyue/自举/编译器.心`。
18. 把 Windows 版编译器纳入安装器载荷（`rysys/安装/setup.ps1` 新增可选组件），并更新 `ryrel/说明.md` 的安装目录结构说明。

### Phase 4 — 开发体验（完整套件部分）

19. 构建入口：提供 `日月 构建|运行|测试` 子命令包装（若编译器未自带，则写 `rysys/工具/日月包装.sh` 安装为 `/资源/bin/日月构建` 等） — 以 `riyue/日月.toml` 为工程清单（键：名称/版本/描述/作者/依赖）。
20. 语法高亮：为 `.心` 与 `.语法` 提供 TextMate 语法（`riyue/工具/高亮/日月.tmLanguage.json` + VSCode 扩展清单），随 SDK 分发。
21. 诊断与 LSP：先在编译器增加 `--诊断=json` 输出，再写最小 LSP 桥（仅诊断 + 跳转） — 归属 `riyue` 仓库，本方案只负责集成与验收。
22. 调试：编译器 `-g` 生成 DWARF；RyCN 内装 `gdb`（或用 SDK 自带 `lldb`）验证断点命中 — 与 `rywsl/工具/验收RyCN.sh:69-74` 的 loader 测试同层验证。
23. 包管理：以 `标准库/包管理.心` 为基线，提供本地索引与 `日月 取` 命令；发布前只做**本地/离线**索引，不承诺公网仓库 — 对应 P0 的 `rysys/src/pacman` 不引入（`docs/superpowers/specs/2026-12-04-reproducible-build-design.md:30` 明确排除 pacman 包）。

### Phase 5 — 双形态交付与发布

24. rootfs 内置形态：确认 P1-8 的安装路径与体积门限，`rywsl/工具/验收RyCN.sh` 新增第 11 节「日月开发环境」≥ 11 项（`日月 --版本`、编译、运行、标准库抽查 3 个模块、语法规范存在、垫片可解析、单文件体积、无 glibc 依赖等） — 对应 AC-7。
25. 独立 SDK 形态：新增 `rysys/工具/打包日月SDK.sh`，产出 `日月-SDK-0-linux-x86_64.tar.gz`（编译器 + 标准库 + 语法规范 + 示例 + 测试 + 高亮 + LSP 说明），时间戳归一，附 `sha256` — 对应 AC-5/AC-6。
26. 发布：`ryrel` Release `v0-riyue` 追加 SDK 资产与更新后的 rootfs；README 的资产表同步（注意 GitHub 会剥离中文资产名，沿用「ASCII 资产名 + 中文对应说明」的既有做法） — `ryrel/README.md:16-35`。
27. 文档：`rysys/docs/日月开发环境.md`（新增）写安装、路径、双端差异、故障排查；`ryrel/说明.md` 增加开发环境章节。

## Workspace setup

- 实施前在 `rysys`、`rywsl` 分别执行 `git status --short` 与 `git branch --show-current`；
- 当前两仓库均在 `main` 且工作区干净 → 建议为本方案建分支/工作树：`git worktree add -b feat/riyue-dev-env ../rysys-dev-env`（`rywsl` 同理）；
- `riyue` 为外部仓库，克隆后**不修改**上游实现（诊断/LSP 除外，且需单独分支与 PR）；
- 本方案会改多文件与构建脚本，实施前确认无未提交的产物改动（`产物/*.tar.gz` 被 `.gitignore` 覆盖，不受影响）。

## Risks & mitigations

| 风险 | 触发信号 | 缓解 |
| --- | --- | --- |
| Linux LLVM dev 不完整（缺头/缺组件库） | `llvm-config --libs core orcjit` 报缺失 | 先用 `cmake --install` 补装；仍缺则基于 `/src/llvm-build` 增量构建所需组件（不重建全量） |
| `--targets-built` 仅 X86，Makefile 要 AArch64/WASM | 链接期 `-lLLVMAArch64CodeGen` 缺失 | P1 先改 Makefile 只保留 X86 目标（记录偏差），AArch64/WASM 作为 P3 后续 |
| 代码生成仅支持 PE（ELF 缺失） | P0 判定为 N | 在 `源/后端/LLVM辅助.cpp` 增加 ELF 目标三元组与 lld 调用；工作量集中在后端，与前端无关 |
| 编译器动态依赖 glibc，RyCN 无法运行 | `ldd` 显示 `libc.so.6` | 静态链接（`-static-libstdc++ -static-libgcc` + musl 目标）或 musl 重编；体积超限则改 SDK-only 交付 |
| 种子二进制不可得 | `编译器/归档/` 无产物 | 用 `build.sh` 在本机 Windows 环境重建种子；再不可得则先在 AlpineCN 用 C++ 源码编出种子（Makefile 已支持 Linux） |
| 标准库 42 模块在 Linux 失败面大 | 矩阵首次运行失败数 > 10 | 分批：先 20 核心模块进 v0，其余模块随 SDK 增量；失败模块记录到 `rysys/测试/标准库矩阵基线.txt` |
| 镜像体积超预算 | rootfs 增量 > 8 MB | 编译器静态链接后仍超标 → rootfs 内置改为「仅标准库 + 语法」，编译器只进 SDK（需用户确认降级） |
| 双端行为漂移 | 同一用例端间输出不一致 | 垫片符号强制一一对应；`.心` 层禁止平台分支；一致性测试进验收 |
| 中文路径/挂载限制 | `日月` 在 `/mnt/c` 下编译失败 | 沿用 `工具/中文布局映射.sh` 的 Linux 原生临时目录约定（`/tmp`），不在 drvfs 上构建 |

## Verification steps

- AC-1：`wsl -d RyCN --cd / -- /资源/bin/日月 示例/你好.心 出/你好` 后 `wsl -d RyCN --cd / -- /出/你好`；退出码与 stdout 断言。
- AC-2：Windows PowerShell 执行 `日月.exe 示例\你好.心 出\你好.exe; .\出\你好.exe`，比对 stdout。
- AC-3：`sh rysys/测试/标准库矩阵.sh --平台 linux`，输出 `42/42`；Windows 侧 `标准库矩阵.ps1` 同表。
- AC-4：`sh rysys/源/日月运行时/工具/运行符合性.sh`（改造后支持双端），断言 `符合性:通过` 计数 = 用例总数。
- AC-5：`du -sb` 对比 rootfs 增量；`tar -tzf` 统计 SDK 大小。
- AC-6：两次干净构建后 `sha256sum 日月-SDK-*.tar.gz` 比对。
- AC-7：`wsl -d RyCN --cd / -- /bin/sh /mnt/c/src/wsl/rywsl/工具/验收RyCN.sh`，断言 `PASS≥45 且 FAIL=0`。
- AC-8：`gh release view v0-riyue --json assets`（或 API）核对资产清单与大小。

## Pre-mortem（deliberate）

1. **Scenario**：P1 编出的 `日月` 在 RyCN 内启动即 `not found`（动态链接器缺失）。
   **Trigger**：`ldd` 显示 `libstdc++.so.6`。
   **Mitigation**：静态链接并在 rootfs 组装期加 `日月` 启动自检（`--版本`），失败即中止打包。
2. **Scenario**：标准库矩阵长期停在 20/42，SDK 发布时宣称「完整」被证伪。
   **Trigger**：连续两个里程碑矩阵无新增通过项。
   **Mitigation**：AC-3 拆成「v0 20/42」与「v1 42/42」两级，发布说明只写实际通过数。
3. **Scenario**：中文 LLVM 与 riyue 的 API 版本漂移，换机后无法重建编译器。
   **Trigger**：`llvm-config --version` 不是 23.x，或组件库名变化。
   **Mitigation**：`riyue.lock` 记录 commit + LLVM 版本 + 校验和；构建脚本首行断言版本，不匹配即失败。

## Expanded test plan

- **Unit**：编译器前端（词法/语法）用例 —— 直接复用 `riyue/编译器/*测试.心`；矩阵脚本按文件级判定。
- **Integration**：标准库 42 模块 × 2 平台编译矩阵；符合性用例运行（`.心` → 可执行 → 断言 `符合性:通过`）。
- **E2E**：干净 RyCN 导入 → 写 `.心` → 编译 → 运行 → `日月 测试`；Windows 安装器安装 → 同样流程。
- **Observability**：构建脚本输出统一前缀（`==>`/`错误:`）；矩阵产出 `平台|模块|结果|耗时` 表；验收脚本维持 `PASS/FAIL` 计数与退出码语义。

## ADR

- **Decision**：以 `swizl/riyue` 为唯一实现来源，复用 AlpineCN 的 `/src/llvm23` 建 Linux 基线，先打通 RyCN 最小闭环（编译+运行+标准库），再对齐 Windows 与自举链，最后补开发体验并按「rootfs 内置精简 + 独立 SDK」双形态发布。
- **Drivers**：端到端可用性、双端一致性、可复现、复用现有 LLVM 资产。
- **Alternatives**：Option A 选定；Option B 因本机缺 MSYS2/D: 环境而放弃作为主路径，保留为种子应急；Option C 作为 LLVM 补齐失败时的降级路径。
- **Why chosen**：A 与现有 RyCN 发布链同源，可在不引入 Windows 构建环境的前提下先拿到 AC-1；且 LLVM 已在镜像构建机内，复用成本最低。
- **Consequences**：新增外部仓库依赖与锁文件；rootfs 体积受 8 MB 硬门限约束，可能迫使编译器改静态链接；标准库覆盖需分两级发布。
- **Follow-ups**：AArch64/WebAssembly 目标（P3 之后）、公网包索引、代码签名、语言规范中后端/ABI 章节补写。

## Review trail

- Planner v1：先 Linux 后 Windows，但 AC 写成「能编译能运行」不可二值判定，且未处理 LLVM 仅 X86 的偏差。
- Architect challenge v1：最强反驳是「应先在 Windows 打通，因为 `build.sh` 已可用」——经核实本机无 `D:\src\riyue` 与 MSYS2，反驳不成立但暴露「种子不可得」风险；同时指出体积 vs 开箱即用的真实张力，促成「静态链接 + 8 MB 门限」。
- Critic verdict v1：REVISE —— 缺 P0 门禁、AC-3 未分级、体积无可验证阈值。
- Planner v2：加入 P0 三项二值结论门、AC 全部改为命令级断言、体积门限与降级路径写死。
- Critic verdict v2：APPROVED，保留 2 条意见（见下）。
- Final iterations：2 / 3

**Reservations（保留意见）**

1. P0-3「ELF 代码生成是否已支持」只能靠读后端源码判定，结论可能与实际运行不符；建议 P0 增加一次**实测**：用种子编译一个最小 `.心` 并检查产物 ELF magic（`file` 命令），而不是只读代码。
2. AC-6 要求 SDK 两次构建字节一致，但 riyue 自身未提供 `SOURCE_DATE_EPOCH` 支持；该 AC 可能需要先在 riyue 侧补确定性构建，属于跨仓库依赖，未纳入本方案步骤（见 Open questions）。

## Open questions

- 种子二进制是否存在于 `riyue/编译器/归档/`？（P0 判定，决定是否必须先重建 C++ 种子）
- 镜像体积预算 8 MB 是否可接受，还是改为「rootfs 只放标准库、编译器仅进 SDK」？
- LSP 是否必须在 v0 交付，还是先做语法高亮 + 诊断 JSON？
- riyue 的确定性构建（`__DATE__`/时间戳/路径）是否要单独立项？
