# ADR-AF-001: AgentForge 总体设计

> **状态**: 🟡 **DRAFT** (Sprint 24 Day 1 — 骨架固化, 实施中)
> **创建日期**: 2026-07-15
> **最近修订**: **2026-12-15** —— 决策 1/3 修订（前提证伪 / API 形态失效）、决策 2 **失效**、
> 决策 8 新增（接入方式 `FetchContent` → `find_package(hydraforge)`）、决策 9 新增（治理形态）、
> **附 / 附 2**（Pi 对齐 product 层 4 条 + 「两半」层 4 条的产品半 **当前不立项** + 触发条件）。
> 修订细节见各决策下的「⚠️ 2026-12-14 修订」块与文末决策日志。
> **为何仍是 DRAFT**：架构决策已被**可运行的消费路径**验证（真 `ChatSession` + PDK 工具
> 注册进真实 `IToolRegistry`），但 TUI 与真实 LLM 调用尚未落地 ⇒ 尚不足以按
> §状态更新规则 升级为 Accepted。
> **关联设计**: HydraForge `docs/proposals/implementation/agentforge-mvp-blueprint.md`
> （⚠️ **2026-07-15 的历史蓝图** —— 其接入方式 / 范围 / 治理形态已被本文件取代，见该文件的订正块）
> **关联 ADR**: HydraForge [ADR-0019 IInteractionBus + TUI Chat MVP](../HydraForge/blob/main/docs/adr/adr-0019-iinteraction-bus-mvp.md) / [ADR-0021 PDK Design](../HydraForge/blob/main/docs/adr/adr-0021-pdk-design.md) / [ADR-0020 Thread Model](../HydraForge/blob/main/docs/adr/adr-0020-thread-model-isolation.md) / [ADR-0031 Execution Policy](../HydraForge/blob/main/docs/adr/adr-0031-execution-policy.md) / [ADR-0043 PDK Tool Naming](../HydraForge/blob/main/docs/adr/adr-0043-pdk-tool-naming-convention.md)

---

## 决策摘要 (5 个)

### 决策 1: TUI 库 = FTXUI v6 vendor

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **FTXUI v6 vendor** | ✅ | header-only；与 HydraForge ADR-0019 §5.3 FTXUI 伪代码设计一致；事件循环天然适配 `IInteractionBus::subscribe()` token 流 |
| raw termios | ❌ | 调试 I/O 时间估算 2.5 周；多 panel 难；窗口尺寸自适应难 |
| Inkwell / ncurses | ❌ | 增加学习成本；与 PDK 风格不匹配 |

**演进路径**: Sprint 27 升级多 Panel 时 FTXUI Renderer 抽象让 panel 添加是 copy-paste + 事件分发 2 行变更；未来 web TUI 替换为 `httplib::Server` 即可。

> **⚠️ 2026-12-14 修订（前提证伪，决策本身不变）**：上表 ✅ 行的「**header-only**」是**错的** ——
> FTXUI 6.1.9 带 `src/`（119 个 `.cpp`）。只 `target_include_directories(vendor/ftxui/include)`
> 拿到的是**声明**，链接期必然 undefined reference ⇒ 该用法从未可用过。
> **改法**：`add_subdirectory(vendor/ftxui EXCLUDE_FROM_ALL)` + `FTXUI_BUILD_{EXAMPLES,DOCS,TESTS}=OFF`
> + `FTXUI_ENABLE_INSTALL=OFF` + 链接其正式 target（`screen` / `dom` / `component`）。
> **决策结论不变**（仍选 FTXUI v6 vendor），变的是「怎么用它」。

### 决策 2: Agent Loop = React (`DEFINE_AGENT`)

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **React** | ✅ | 沿用 HydraForge `pdk/g1_coding_assistant/` 2-step ReAct 范式；`SimpleCognitiveOrchestrator` 已有 6/6 测试覆盖；PDK `ReactLoop` Sprint 20 ship |
| PlanExecute | ❌ (MVP) | 5 状态机 + retry 机制对 MVP 过于复杂；Phase 2 升级路径清晰（5 行替换 `LoopType` 模板参数） |
| ForkJoin | ❌ (MVP) | 依赖 `DomainWorkerPool` + 事件订阅同步，需多 agent 协作场景 |

**演进路径**: Sprint 25 升级 `PlanExecute` 仅替换 `AgentLoopType` 模板参数 + 添加规划 prompt 模板；Sprint 28+ 多 agent 协作时加 `ForkJoin`。

> **❌ 2026-12-14 修订（方向反转 —— 本决策失效）**：HydraForge 已把 `DEFINE_AGENT`
> 标为 `[[deprecated]]`（`include/agenticdsl/pdk/agent_macros.h:145-148`，ADR-0089 v1.4 /
> 2026-10-10），废弃理由写明：**改用 `lib/loop/<loop_type>.agent.md`（单趟 DSL）或
> harness turn loop（ADR-0090）**。
> ⇒ 本决策「Agent Loop = `DEFINE_AGENT(React)`」**不再是可行路径**；AgentForge 的
> 循环能力改由 `hydraforge::pdk::ChatSession`（内部即 harness turn loop）提供。
> 见本文件 **决策 8**。

### 决策 3: LLM 接入 = `LLMProviderFactory` + C16 Decorator 链

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **`LLMProviderFactory` + Decorator** | ✅ | 复用 HydraForge C16 ship 的 CostTracking + Compliance + RateLimit 装饰器链；用户配置 `OPENAI_API_KEY` env var 即用 |
| 直连 OpenAI HTTP API | ❌ | 绕过 HydraForge ILLMProvider 抽象，浪费 Sprint 17-21 投资 |
| llama.cpp 本地推理 | ❌ (MVP) | 需要 `pdk/llama_engine/` 12 工具全部实现（当前 🟡 stub） |

**演进路径**: Sprint 27 加 `ModelRouter` 装饰器实现多策略路由；Sprint 28+ 加 Claude / Gemini provider 仅 1 个新 ILLMProvider 子类。

> **⚠️ 2026-12-14 修订（API 形态失效，决策本身不变）**：`LLMProviderFactory::create("openai")`
> 这种**字符串重载**在 HydraForge 当前 HEAD **不存在** —— 实际只有
> `create(const LLMConfig&)` / `create(const LLMConfig&, const CreateOptions&)`
> （`src/common/llm/llm_provider_factory.h:28,30`），而 `LLMConfig` 是聚合体
> （`provider` 字段默认 `"openai"`），`const char*` 无法隐式构造 ⇒ 照原文写**编译不过**。
> **改法**：`LLMConfig cfg; cfg.provider = "openai"; factory.create(cfg)`。
> **决策结论不变**（仍走 factory + 装饰器链），变的是调用形态。

### 决策 4: 工具注册 = DECLARE_TOOL + `register_tool_function` 混用

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **DECLARE_TOOL + `register_tool_function` 混用** | ✅ | 简单工具走 `DECLARE_TOOL` 宏（5 行领域逻辑）；需访问 plugin state 的走 `register_tool_function`（参考 HydraForge `g3_knowledge_base` 范式） |
| 仅 DECLARE_TOOL | ❌ | 不能访问 state，未来扩展阻塞 |
| 仅 `register_tool_function` | ❌ | 失去 PDK 宏的 Schema + 权限自动生成能力 |

**演进路径**: Phase 2 用户自定义工具 plugin 仍可二选一；Phase 3+ 工具 manifest 用 g1 范式（spec 声明依赖）。

### 决策 5: 审批流 = ApprovalHandler stdin transport

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **ApprovalHandler stdin transport** | ✅ | HydraForge ADR-0031 §决策 5 已 ship 3 种 transport（stdin/event_bus/test_auto），stdin 模式适合 TUI 阻塞提示；避免实现 ConfirmationDialog（HydraForge ADR-0004 deferred 债） |
| TUI ConfirmationDialog | ❌ (MVP) | 实现成本高（多 panel + 焦点 + Esc 取消） |
| 默认 auto-approve | ❌ | HydraForge ADR-0031 §决策 6 "YOLO 切换需用户确认"，自动批准破坏安全模型 |

**演进路径**: Sprint 28+ 实现 TUI ConfirmationDialog 填 HydraForge ADR-0004 债；ApprovalHandler 切换 transport 零代码。

### 决策 6: 双 Agent 路由 (2026-09-03 Sprint 25+ U4)

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **Client 内部 `std::unordered_map<std::string, std::unique_ptr<IAgent>>`** | ✅ 接受 | U4 仅 2 个 Agent，map 足够；`agentforge::IAgent` 抽象最小化（virtual `run(const std::string&)` + `agent_id()`）；未来扩展 Registry 再升级 |
| HydraForge `IAgentRegistry` (HydraForge ADR-0082 V1 骨架) | ❌ (U4) | V1 骨架 ship 但 AgentForge 前置阶段未接入；U4 范围内避免双引入 |
| CapabilityRegistry + RemoteAgentAdapter | ❌ (U4) | HydraForge ADR-0060 决策 2，Phase 2 目标 |

**演进路径**: Sprint 28+（AgentForge Phase 3）接入 HydraForge `IAgentRegistry`，将 map 替换为 `IAgentRegistry::register_agent()`。

### 决策 7: Repo 关系 = 维持 dual-repo (2026-09-03 Oracle 复审)

Oracle session `ses_f988ee9adffe86hvD0UBTb3I6h` 用 commit 频率数据证伪"同步开发"前提（HydraForge 3 周 292 commits vs AgentForge 0/3 周）：

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **dual-repo + FetchContent pinned commit** | ✅ 接受 | 0 额外开销；`FetchContent + pinned commit ≈ submodule 语义`但无 git 工作流税 |
| AgentForge 作 HydraForge submodule | ❌ | 方向性错误（依赖反向）；C1 验证目标受损；迁移成本 4-6h |
| HydraForge monorepo 内 `examples/agent_chat/` | ❌ | 蓝图 §二已排除（monorepo = engine 职责） |

**HydraForge pin commit**: `f106c97`（2026-09-03 baseline: docs(active-status): close master plan drift tracking）
**Bump 流程**: 改 SHA → `cmake -B build_with_hf -DAGENTFORGE_FETCH_HYDRAFORGE=ON` → ctest；失败即回滚上一 SHA
**Revisit 触发**: AgentForge 连续 2 周 ≥20 commits/周 且 pin bump 每周 >3 次

> **⚠️ 2026-12-14 修订（本决策被**决策 8** 取代）**：dual-repo 结论保留（AgentForge 仍是
> 独立仓、不做 submodule），但「**FetchContent pinned commit**」这条接入方式被取代 ——
> 详见决策 8。

### 决策 8: HydraForge 接入 = `find_package(hydraforge)`（2026-12-14 新增）

取代决策 7 的接入方式（dual-repo 形态不变）。

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **`find_package(hydraforge REQUIRED)` → `hydraforge::runtime`** | ✅ 接受 | HydraForge 侧 `AGENTICDSL_INSTALL_SDK=ON` 产出可安装 SDK（26+1 归档 + 头 + Config，其内部 `find_dependency(hydraforge_pdk 0.1)`）；下游一行 find_package + 一行 link |
| FetchContent pinned commit（原决策 7） | ❌ 取代 | pin `f106c97`（2026-09-03）落后上游 **3.5 个月** ⇒ 拿不到 pi 对齐 Phase 0-4 的任何成果；且拉全量 monorepo 只为消费，构建成本与版本漂移都不可控 |
| 把 HydraForge 实现塞进 hydraforge-pdk | ❌ | oracle 判定 REJECT：需搬 144 个 `.cpp` / 27.6k 行 + 117 内部头 + 5 个第三方依赖，且独立仓 CMakeLists 每次 sync 都被删 ⇒ 等于「HydraForge 第二份构建」；与 ADR-0021 P1/P3/P5 全面冲突 |

**为什么可行（2026-12-14 实测）**：干净 prefix 安装 SDK 后，一个只写
`find_package(hydraforge REQUIRED)` + `target_link_libraries(app PRIVATE hydraforge::runtime)`
的 consumer 能编译 + 链接 + 运行；`ChatSession` 的头路径与实现归档都从安装树解析。

**两个必须知道的契约**（SDK Config 携带，不是靠文档口口相传）：
- **C++23**：HydraForge 公共头以 C++23 编译 ⇒ 本仓 `CMAKE_CXX_STANDARD` 必须是 23。
- **`CPPHTTPLIB_OPENSSL_SUPPORT`**：cpp-httplib 是 header-only，该宏改变 `Client/SSLClient`
  的类布局与 inline 体。HydraForge 侧原是**目录级** define（不随导出传递）⇒ 已由 SDK 的
  `INTERFACE_COMPILE_DEFINITIONS` 强制给下游。下游**不得**自行 `#define` / `#undef` 它。

**Bump 流程**（取代 pin SHA 那套）：升级 SDK 安装前缀 → 重建 → `ctest`。
**`AGENTFORGE_WITH_HYDRAFORGE=OFF`**：保留「仅 mock、不装 SDK」的骨架模式（那句 11 个
hermetic 用例仍可跑）。

### 决策 9: 治理形态 = 轻量单人范式，不引入 rdd-workflow（2026-12-15 新增）

| 选项 | 接受/拒绝 | 理由 |
|------|:---------:|------|
| **沿用项目已确立的单人范式**（GitHub Issue 作单一审查入口 + 本 ADR 决策日志 + `docs/ADR-AF-XXX-*.md` 编号约定） | ✅ 接受 | 单仓单产品；HydraForge 那套（openspec + `.rddf` + 提案台账 + 9 个治理守卫 + 形态守卫 + ratchet）的重量是为「多模块引擎 + 大量历史」设计的，照搬会 **~90% 空转** |
| 引入 HydraForge 的 rdd-workflow（openspec + `.rddf` + 提案台账） | ❌ | 同上；且单仓引入「提案 → change → 归档」三段式，对一个 540 行规模的产品是纯开销 |
| 纯 ADR（无 issue、无决策文件） | ❌ | 重大变更需要**单一审查入口**（Self-Review Checklist + 24h Cooling-Off），这是项目已确立的模式 |

**落点表**：

| 事项 | 落点 |
|------|------|
| 架构决策 | 本文件「决策」段（编号连续）+ 末尾决策日志表 |
| 重大变更的审查入口 | **GitHub Issue**（单一入口）+ issue 内嵌 Self-Review Checklist |
| 决策文件编号 | `docs/ADR-AF-XXX-<slug>.md`（编号连续，不复用不重排） |
| 发布记录 | commit message + 本文件决策日志（**不在 `AGENTS.md` 堆流水账**） |
| 计数类状态（ctest 数等） | **不在 `AGENTS.md` 维护** —— 权威值以 `ctest -N` / `git log` 实测为准 |

**边界（2026-12-15 复核）**：本仓**不引入** openspec / `.rddf` 目录体系。
若将来本仓需要「多模块 + 多人 + 大量历史」，再重新评估（届时走 HydraForge 的同款机制，不自造）。

### 附: Pi 对齐的 product 层条目 —— **当前不立项**（2026-12-15）

HydraForge 侧 `docs/architecture/2026-11-30-coding-agent-phase1-as-built.md` §四.1a B 已把 K 组
（#72–#81）按「是否依赖具体交互形态」分层，本仓承接其中 **product 层 3 条 + #52 的 UI 面**：

| # | 条目 | 规模（HydraForge 侧 2026-12-08 估） |
|---|---|---|
| **#79** | 键位面（30 个 action） | 大 —— 依赖组件模型改造 |
| **#80** | 主题 / 终端显示（truecolor · OSC 8 hyperlink · inline image · OSC 9;4 进度 · OSC 52 剪贴板 · fullscreen TUI） | 大 —— 同上 |
| **#81** | 扩展 UI / RPC 扩展 UI（`ctx.ui` 9 请求 + 4 类 renderer + `registerShortcut` / `registerFlag`） | 大 —— 同上（= #52 的 UI 面） |

**裁决（2026-12-15，作者）**：**当前不立项**。理由：三条**都**依赖「组件模型」级改造
（当前是行编辑界面）⇒ 是**交互面重写项目**而非零散任务；而本仓定位是**工程验证**
（证明 PDK/SDK 能驱动真实应用），该目标已被 `tests/test_hydraforge_consumption.cpp` 覆盖
（`runtime_ready()` + `has_tool("af_probe")` 证明 PDK 制品真的进了运行时）。

**触发条件**：本仓定位由「工程验证」升级为「正式产品」⇒ 届时**合并成一个提案**
（组件模型 + 键位 + 主题 + 扩展 UI），**不是 3 个**。

### 附 2: Pi 对齐 K 组「两半」层的**产品半** —— **当前不立项**（2026-12-15）

K 组按「是否依赖具体交互形态」分层后，**两半**层的 4 条（#72 / #75 / #76 / #78）
各有一半落在本仓（呈现 / 交互），另一半落在 HydraForge（引擎 API）：

| # | 条目 | 本仓（产品）半 | HydraForge（引擎）半 |
|---|---|---|---|
| **#72** | 斜杠命令面 | 补全 / 搜索 / 呈现 | 命令**注册 / 执行**（`DECLARE_COMMAND` + `ICommandRegistry` 已有） |
| **#75** | 导出 / 分享 / 复制 | 触发入口 + 产物呈现 | 序列化 / 导出 **API** |
| **#76** | 用户 `!` bash | `!` 前缀交互 | `BashExecutionMessage` **entry 类型** |
| **#78** | 设置面 | 设置 **UI** | 配置**模型 / 作用域 / 键语义** |

**裁决（2026-12-15，作者）**：**当前不立项**（与上节 product 3 条同批次、同理由）。
⇒ HydraForge 侧已同步把**引擎半**写死为「当前不立项」+ 触发条件
（`.rddf/roadmap/2026-11-27-pi-alignment-roadmap.md` §六「K 组剩余 8 条写死为『当前不立项』」）。

**触发条件（两侧共用同一条 ⇒ 触发时合并成一个跨仓提案）**：
① 本仓定位由「工程验证」升级为「正式产品」**且**其提出该面的具体需求；**或**
② 出现**另一个带交互层的 SDK 消费方**并提出需求。
⇒ 届时**引擎半**在 HydraForge 立提案、**产品半**在本仓立提案，**两侧合起来是一个交互面重写**，
不是 4 个零散任务。
⚠️ **理由链（与上节同源）**：引擎半的唯一产品侧承接方就是本仓；本仓不做交互面
⇒ 引擎半做出来也是「没有消费者的 UI API」⇒ 与 product 3 条同一处置。

---

## 详细蓝图

实施 Day-by-Day 计划、风险评估、Sprint 24-29 演进路径见：

👉 **[HydraForge `docs/proposals/implementation/agentforge-mvp-blueprint.md`](https://github.com/chisuhua/HydraForge/blob/main/docs/proposals/implementation/agentforge-mvp-blueprint.md)** (295 行)

---

## 决策日志

| 日期 | 决策 | 依据 |
|------|------|------|
| 2026-07-15 | TUI 库 = FTXUI v6 vendor | HydraForge ADR-0019 §5.3 设计一致 + header-only |
| 2026-07-15 | Agent Loop = React | HydraForge `pdk/g1_coding_assistant/` 范式 |
| 2026-07-15 | LLM = `LLMProviderFactory` + C16 Decorator 链 | 复用 Sprint 21 ship 投资 |
| 2026-07-15 | 工具注册混用 | g1 + g3 双范式覆盖 |
| 2026-07-15 | 审批 = stdin transport | 避免实现 ConfirmationDialog deferred 债 |
| 2026-07-15 | HydraForge Runtime 接入 = `FetchContent` | 绕过无 install rules 鸡生蛋 |
| 2026-07-15 | Repo = 新建 `chisuhua/AgentForge` (非 hydraforge-pdk) | Oracle 验证 + HydraForge ADR-0021 §7 字面判读 |
| **2026-12-14** | **决策 1 修订**：FTXUI 用法改 `add_subdirectory` + 正式 target（「header-only」前提证伪） | FTXUI 6.1.9 实带 `src/`（119 cpp）；实链接失败暴露 |
| **2026-12-14** | **决策 2 失效**：`DEFINE_AGENT` 在 HydraForge HEAD 已 `[[deprecated]]` ⇒ 改由 `ChatSession`（harness turn loop）提供循环能力 | `agent_macros.h:145-148` / ADR-0089 v1.4 / ADR-0090 |
| **2026-12-14** | **决策 3 修订**：`create("openai")` 无此重载 ⇒ 改 `create(LLMConfig)` | `llm_provider_factory.h:28,30` |
| **2026-12-14** | **决策 8 新增**：接入方式 `FetchContent` → `find_package(hydraforge)`；标准提到 C++23 | HydraForge 侧 SDK 包落地（实测 consumer 通过）；原 pin 落后 3.5 个月 |
| **2026-12-15** | **决策 9 新增**：治理形态 = 轻量单人范式（GitHub Issue 单一审查入口 + 本文件决策日志 + `docs/ADR-AF-XXX-*.md` 编号约定），**不引入** rdd-workflow | 单仓单产品；HydraForge 那套治理的重量是为多模块引擎设计的，照搬 ~90% 空转 |
| **2026-12-15** | Pi 对齐 **product 层 4 条**（#79/#80/#81 + #52 UI 面）**当前不立项**；触发条件 = 本仓定位升级为「正式产品」 | 三条都依赖组件模型级改造 ⇒ 交互面重写量级；工程验证定位已被真消费守卫覆盖 |
| **2026-12-15** | Pi 对齐 K 组「两半」层 4 条（#72/#75/#76/#78）的**产品半** **当前不立项**；触发条件与上条同源（另有「出现另一个带交互层的 SDK 消费方」分支）；HydraForge 侧引擎半已同步写死 | 引擎半的唯一产品侧承接方就是本仓；本仓不做交互面 ⇒ 引擎半亦无消费者（与 product 3 条同一处置） |
| **2026-12-16** | **SDK 重装**（HydraForge `217c8111`）；**插件发现约定定死**：安装态（`<prefix>/bin`）走 SDK 默认发现，开发态用 `hydraforge_SDK_PLUGIN_ROOT` | HydraForge 本轮（A1–A3）新增 `harness.token.delta` / `ITurnProvider::generate_stream` / prefix 默认发现 / `model_router` 进 SDK 发布面 |

---

## 状态更新规则

本文档在 Sprint 24 末 (2026-07-29) 升级为 ✅ **Accepted**，届时移除 `DRAFT` 标记 + 添加实施验证段落（CTest/77 基线保护 / 7 工具测试覆盖 / TUI 渲染验证）。

---

## §Day 4 更新 (2026-07-15) — Oracle Option D 路径完成

**事件**: Day 3 STOP 触发 (FetchContent blocked on `external/taskflow` missing) 后, Oracle 推荐 Option D: **直接在 HydraForge 修根本原因**, 优于 MockLLMProvider 旁路方案。

**执行结果**:

| 步骤 | 状态 | 验证 |
|------|:---:|------|
| HydraForge commit `a413c24` (4 files) — minimal CMakeLists + LICENSE + TaskflowConfig.cmake.in | ✅ | 已 push 到 remote |
| HydraForge commit `ab0be49` (88 files) — taskflow/ + cmake/ 核心库 (1.1MB) | ✅ | 已 push 到 remote |
| HydraForge 验证 | ✅ | cmake configure OK + 77/77 ctest PASS 零回归 |
| 3rd-party/ (35MB benchmarks/tests deps) | ⏸ **未 vendored** | 验证: cmake configure 仍 OK (TF_BUILD_TESTS=OFF + TF_BUILD_BENCHMARKS=OFF) + 77/77 ctest PASS; 不需要 |
| AgentForge FetchContent 验证 | ✅ | `cmake -DAGENTFORGE_FETCH_HYDRAFORGE=ON` 33.8s 通过, HydraForge Runtime + PDK enabled |

**§已知限制 (Day 3) 撤销**: 限制 1 (FetchContent blocked) 已通过 Option D 修复, 不再适用. 撤销 Day 3 pivot 决策 (Mock-only 路径不再需要).

**§决策 3 (LLM 接入) 恢复**: Day 4+ 恢复原始计划 - `LLMProviderFactory::create("openai")` + C16 Decorator 链 (CostTracking + RateLimit).

**偏离 HydraForge 现有 submodule 模式 (nlohmann_json/inja/yaml-cpp)**: 选择 vendored 而非 submodule, 原因:
- github.com TLS 不稳定 (240s git submodule add timeout, GnuTLS recv -110)
- vendored = 消费者无需 git submodule update --init (减少摩擦)
- 1.1MB 体积可接受 (vs HydraForge 总数 ~50MB)

**§下一决策点**:

1. **2026-07-29 (Sprint 24 末验收)**: 评估 3 个决策点
   - (a) AgentForge Day 5-8 工具开发是否按原计划前进 (DECLARE_TOOL × 5)
   - (b) Day 9 真实 LLM 端到端 (OpenAI API key + Decorator 链) 是否能跑通
   - (c) Sprint 25 是否启动第二 domain agent (`sql_assistant` / `doc_writer`)

2. **Sprint 25 末 (2026-08-12)**: 评估 Phase 6 服务化是否重启 (per HydraForge plan §六)

3. **HydraForge 侧 deferred 事项**: install rules + `find_package(HydraForge ...)` consumer entry 提案 (不阻塞 Sprint 24, Sprint 25+ 评估)