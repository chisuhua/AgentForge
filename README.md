# AgentForge

> **TUI programming assistant built on HydraForge PDK**
> **Status**: Sprint 25+ U4 — dual-domain agent baseline (per `docs/ADR-AF-001-design.md` §决策 1-7)
> **关联设计**: [`HydraForge/docs/proposals/implementation/agentforge-mvp-blueprint.md`](https://github.com/chisuhua/HydraForge/blob/main/docs/proposals/implementation/agentforge-mvp-blueprint.md)

## 是什么

AgentForge 是 HydraForge 的下游项目 — 基于 HydraForge Plugin Development Kit (PDK) 构建**领域专用 Agent**。本仓库聚焦首个领域：**TUI 编程助手**（harness/TUI-style programming assistant）。

```
┌──────────────────────────────────────────────────┐
│  AgentForge (this repo)                           │
│  ├─ TUI shell (FTXUI v6, vendor)                  │
│  ├─ 2 domain agents (U4 baseline):                 │
│  │    ├─ coding_assistant (mock 路径)              │
│  │    └─ doc_writer (mock 路径)                    │
│  ├─ 7 fs/* + shell/exec tools (DECLARE_TOOL)       │
│  └─ HydraForgeClient (Client 内部 IAgent map)    │
└──────────────────────────────────────────────────┘
           │ consumes
           ▼
┌──────────────────────────────────────────────────┐
│  HydraForge Runtime + PDK (vendored via           │
│  FetchContent + find_package(hydraforge_pdk))    │
└──────────────────────────────────────────────────┘
```

## 为什么

HydraForge PDK + IInteractionBus + DECLARE_TOOL 已 ship 完 15 个 PDK 测试 + 51/51 ctest 通过，但**没有真实下游消费者**验证 PDK 是否能驱动 TUI 应用。AgentForge 是第一个真实 PDK 消费者，反向验证 HydraForge 设计正确性。

> ✅ **2026-12-14 起这句话变成事实而非意图**：`initialize()` 现在真的构造
> `DSLEngine → InMemoryBus → ToolRegistry → ChatSession`，并把 PDK 宏声明的工具
> 注册进真实 `IToolRegistry`（守卫 `tests/test_hydraforge_consumption.cpp`）。

U4 (2026-09-03) 解锁 Phase 7a 启动条件 C1：AgentForge 拥有 **≥2 个可独立运行**的领域 agent。

## 当前状态 (2026-12-14)

- ✅ `chisuhua/AgentForge` repo created (public)
- ✅ 蓝图设计固化: HydraForge `docs/proposals/implementation/agentforge-mvp-blueprint.md` (295 行)
- ✅ ADR-AF-001 §决策 1-7（新增 §决策 6 双 Agent 路由 + §决策 7 dual-repo 确认）
- ✅ Sprint 24 Day 1-2 skeleton（CMake 骨架 + FTXUI vendor + hello world）
- ✅ **Sprint 25+ U4: dual-domain agent baseline** — `coding_assistant` + `doc_writer` 共存
- ✅ MockLLM 驱动的双 Agent 集成测试通过（**13 test cases / 45 assertions**）
- ✅ **2026-12-14 Phase 5: 第一次真实消费** —— 通过 `find_package(hydraforge)` 链接
  HydraForge SDK；`initialize()` 真的构造 `DSLEngine → InMemoryBus → ToolRegistry →
  ChatSession`，并把 PDK `DECLARE_TOOL` 声明的工具注册进**真实的** `IToolRegistry`
  （守卫 `tests/test_hydraforge_consumption.cpp`）。⇒ HydraForge README 那句
  「PDK 已 ship 但没有真实下游消费者」**自此不再成立**。
- 🟡 TUI 与真实 LLM 调用仍 deferred（`vendor/ftxui` 现在已是**可链接的库**，
  `screen`/`dom`/`component` 可用；入口仍是纯文本）

## 架构决策摘要

详细见 `docs/ADR-AF-001-design.md` §决策 1-7：

| 维度 | 决策 |
|------|------|
| TUI 库 | FTXUI v6 vendor，**`add_subdirectory` + 链接 `screen`/`dom`/`component`**（非 header-only，2026-12-14 订正） |
| Agent Loop | **`hydraforge::pdk::ChatSession`（harness turn loop）** —— 原定的 `DEFINE_AGENT` 已在 HydraForge 侧 `[[deprecated]]`（2026-12-14 订正） |
| LLM 接入 | `LLMProviderFactory::create(LLMConfig)` + C16 Decorator 链（`create("openai")` 无此重载） |
| 工具注册 | DECLARE_TOOL + `register_tool_function_json` 混用 |
| 审批流 | ApprovalHandler stdin transport |
| **双 Agent 路由** | **Client 内部 `std::unordered_map<std::string, std::unique_ptr<IAgent>>`** |
| **HydraForge 接入** | **`find_package(hydraforge)` → `hydraforge::runtime`**（2026-12-14 取代 FetchContent pinned commit） |
| **Repo 关系** | **dual-repo**（形态不变；接入方式见上一行） |

## 快速开始

```bash
# 前置：先安装 HydraForge SDK + PDK（两处 install 前缀下面用同一个）
#   HydraForge:  cmake -S . -B build -DAGENTICDSL_INSTALL_SDK=ON \
#                       -DCMAKE_INSTALL_PREFIX=<hf-prefix> && cmake --build build && cmake --install build
#   hydraforge-pdk: 见该仓 README（CMakeLists 由 HydraForge 的 scripts/sync-pdk.sh 生成）
# 本仓是真实消费者：默认 AGENTFORGE_WITH_HYDRAFORGE=ON ⇒ find_package(hydraforge REQUIRED)

cmake -S . -B build \
      -DCMAKE_PREFIX_PATH="<hf-prefix>;<pdk-prefix>"
cmake --build build -j"$(nproc)"
./build/agentforge
# 预期输出包含：
#   HydraForge runtime: assembled (ChatSession)
#   probe tool registered: yes

# 测试
cmake -S . -B build/tests -DAGENTFORGE_BUILD_TESTS=ON \
      -DCMAKE_PREFIX_PATH="<hf-prefix>;<pdk-prefix>"
cmake --build build/tests --target agentforge_tests -j"$(nproc)"
ctest --test-dir build/tests --output-on-failure
# 预期: 1/1 test, 13/13 cases pass

# 仅骨架 / 不装 SDK（保留 mock 路径）
cmake -S . -B build -DAGENTFORGE_WITH_HYDRAFORGE=OFF
```

## 标准化要求

- **C++23**（HydraForge 公共头以 C++23 编译）
- **CMake >= 3.24**（SDK Config 用 `$<LINK_GROUP:RESCAN,...>` 解决静态库链接顺序）
- 不要自行 `#define` / `#undef` **`CPPHTTPLIB_OPENSSL_SUPPORT`** —— 由 SDK 的
  `INTERFACE_COMPILE_DEFINITIONS` 提供，篡改会造成 ODR 违例（见 ADR-AF-001 决策 8）

## 演进路径

6 Sprint 增量演进（详细见 blueprint §六）：

| Sprint | 加什么 |
|--------|--------|
| 24 | MVP 本体 (TUI + React + 7 工具) |
| 25 | 真实 LLM 接入 + **第 2 个 domain agent (`doc_writer`)** ← **U4 2026-09-03 已 ship baseline** |
| 26 | 用户插件加载 (`engine.load_plugin()`) |
| 27 | 多 Panel TUI + ModelRouter plugin |
| 28 | 流式 Token 渲染 + TUI ConfirmationDialog |
| 29+ | Session 持久化升级 + 多 agent 协作 (ForkJoin) |

## License

Apache 2.0 — 与 HydraForge 一致。

## 治理形态（轻量，单人开发）

本仓**不引入** HydraForge 的 rdd-workflow（openspec + `.rddf` + 提案台账 + 守卫链）——
那套是为「多模块引擎 + 大量历史」设计的，单仓单产品照搬会 ~90% 空转。沿用项目已确立的单人范式：

| 事项 | 落点 |
|------|------|
| 架构决策 | [`docs/ADR-AF-001-design.md`](docs/ADR-AF-001-design.md) 的决策段（编号 1–9）+ 决策日志 |
| 重大变更的审查入口 | **GitHub Issue**（单一入口）+ issue 内嵌 Self-Review Checklist |
| 决策文件编号 | `docs/ADR-AF-XXX-<slug>.md`（编号连续） |
| 计数类状态 | 不在文档里维护 —— 权威值以 `ctest -N` / `git log` 实测为准 |

## 与 HydraForge 的关系

- **独立仓**，只**消费** HydraForge SDK/PDK 安装包（不 fork、不 vendored 源码）
- 接入方式：`find_package(hydraforge REQUIRED)` → `hydraforge::runtime`
  （SDK 内部 `find_dependency(hydraforge_pdk 0.1)` ⇒ **两家装在同一个 prefix** 时，
  下游只需一个 `CMAKE_PREFIX_PATH`）
- Pi 机制对齐的权威在 HydraForge 侧
  （`docs/architecture/2026-11-30-coding-agent-phase1-as-built.md` §三.2）；
  本仓承接其中 **product 层 4 条**（#79 键位面 · #80 主题/终端 · #81 扩展 UI + #52 的 UI 面）
  ⇒ **当前不立项**（工程验证定位；触发条件 = 升级为正式产品 ⇒ 合并成一个提案）

## 关联

- HydraForge monorepo: https://github.com/chisuhua/HydraForge
- HydraForge PDK standalone: https://github.com/chisuhua/hydraforge-pdk
- 设计蓝图: https://github.com/chisuhua/HydraForge/blob/main/docs/proposals/implementation/agentforge-mvp-blueprint.md
- 本仓架构决策: [`docs/ADR-AF-001-design.md`](docs/ADR-AF-001-design.md)
- 本仓运行时契约与入口索引: [`AGENTS.md`](AGENTS.md)