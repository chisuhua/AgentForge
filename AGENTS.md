# AgentForge

> **TUI programming assistant built on HydraForge PDK**
> **定位**: HydraForge 的**第一个真实下游消费者** —— 验证「HydraForge 的 SDK/PDK 能不能驱动一个真实应用」。
> **关联**: HydraForge `docs/proposals/implementation/agentforge-mvp-blueprint.md`
> （⚠️ **2026-07-15 的历史蓝图** —— 接入方式 / 范围 / 治理形态已被本仓 ADR-AF-001 取代，见该文件的订正块）·
> 本仓 `docs/ADR-AF-001-design.md`（架构决策，含 2026-12-14/15 修订）

## 是什么

基于 **HydraForge SDK**（`find_package(hydraforge)` → `hydraforge::runtime`）构建的 TUI 编程助手。
当前有两个领域 agent：`coding_assistant` 与 `doc_writer`。

## 不是什么（边界）

- ❌ **不是** HydraForge 的一部分 —— 独立仓、独立版本、只**消费** SDK/PDK
- ❌ **不** fork / vendored HydraForge 源码 —— 只用安装包
- ❌ **不** 复制 HydraForge 的能力（turn 循环、压缩、会话树、工具治理都在 SDK 里）
- ❌ **不** 在本仓实现引擎层能力 —— 缺什么先问上游

## 构建与测试

```bash
# 前置：装 HydraForge SDK + hydraforge-pdk 到**同一个 prefix**
#   HydraForge:   cmake -S . -B build -DAGENTICDSL_INSTALL_SDK=ON \
#                       -DCMAKE_INSTALL_PREFIX=<prefix> && cmake --build build && cmake --install build
#   hydraforge-pdk: 见该仓 README（CMakeLists 由 HydraForge 的 scripts/sync-pdk.sh 生成）
PREFIX=<hf-prefix>          # SDK 与 PDK 装在同一处 ⇒ 下游只需一个 CMAKE_PREFIX_PATH

cmake -S . -B build -DCMAKE_PREFIX_PATH="$PREFIX"
cmake --build build -j"$(nproc)"
./build/agentforge

cmake -S . -B build/tests -DAGENTFORGE_BUILD_TESTS=ON -DCMAKE_PREFIX_PATH="$PREFIX"
cmake --build build/tests --target agentforge_tests -j"$(nproc)"
ctest --test-dir build/tests --output-on-failure
```

- `AGENTFORGE_WITH_HYDRAFORGE=OFF` ⇒ 骨架/mock 模式（不装 SDK 也能构建那 11 个 hermetic 用例）
- **必须 C++23**（HydraForge 公共头以 C++23 编译）；**必须 CMake ≥ 3.24**（SDK Config 用 `$<LINK_GROUP:RESCAN,...>`）
- ⚠️ **不要**自行 `#define` / `#undef` `CPPHTTPLIB_OPENSSL_SUPPORT` —— 由 SDK 的
  `INTERFACE_COMPILE_DEFINITIONS` 提供，篡改会造成 ODR 违例（见 `docs/ADR-AF-001-design.md` 决策 8）
- **SDK 插件发现（2026-12-16，SDK 217c8111）**：装到 `<prefix>/lib/pdk/<name>/` 的插件，
  **安装态**（`cmake --install` → `<prefix>/bin/agentforge`）由 `PluginLoader` 按可执行文件位置
  自动发现（默认，无需 `HYDRAFORGE_PLUGIN_PATH`）；**开发态**从 `build/` 直接跑时用 SDK
  Config 导出的 CMake 变量 `hydraforge_SDK_PLUGIN_ROOT`（亦可经 `HYDRAFORGE_PLUGIN_PATH` 传给 loader）
- **CI**（2026-12-16）：`.github/workflows/ci.yml` 两个 job —— `skeleton`（不装 SDK，hermetic）
  与 `sdk-consume`（从 HydraForge + hydraforge-pdk 主仓构建安装 SDK ⇒ 真消费路径）。
  轻量单人范式（决策 9）⇒ CI **不引入** rdd-workflow / openspec / .rddf 守卫链。
- **SDK 217c8111 新增可用面**（2026-12-16）：`harness.token.delta` 总线事件（token 级流式增量）·
  `ITurnProvider::generate_stream`（`TurnProviderAdapter` opt-in streaming，仅无 tools 请求）·
  SDK prefix 插件默认发现 · `model_router` 插件进 SDK 发布面

## 架构速查

| 关注点 | 位置 |
|--------|------|
| 客户端（装配 + 真实消费） | `src/hydraforge_client.cpp`（pimpl；`initialize()` 真的构造 `DSLEngine → InMemoryBus → ToolRegistry → ChatSession`） |
| 领域 agent | `src/agents/{coding_assistant,doc_writer}.cpp`（`agentforge::IAgent`，**故意不依赖 PDK**） |
| agent 抽象 | `include/agentforge/agents/agent_interface.h` |
| 入口 | `src/main.cpp`（当前是纯文本；TUI 骨架属后续阶段） |
| 架构决策 | `docs/ADR-AF-001-design.md`（决策 1–9 + 决策日志） |
| 真实消费守卫 | `tests/test_hydraforge_consumption.cpp`（`runtime_ready()` + `has_tool("af_probe")`） |
| 平台决策 | `docs/plans/local-llama-integration.md`（🔍 PLANNING，启动条件 C-1..C-4 **当前全不满足** ⇒ 不启动） |

## 治理形态（轻量，单人开发）

本仓**不引入** HydraForge 的 rdd-workflow（openspec + .rddf + 提案台账 + 守卫链）——
那套是为「多模块引擎 + 大量历史」设计的，单仓单产品照搬会**~90% 空转**。沿用项目已确立的单人范式：

| 事项 | 落点 |
|------|------|
| 架构决策 | `docs/ADR-AF-001-design.md` 的**决策**段（编号连续）+ 末尾**决策日志**表 |
| 重大变更的审查入口 | **GitHub Issue**（单一入口）+ issue 内嵌 Self-Review Checklist |
| 决策文件编号 | `docs/ADR-AF-XXX-<slug>.md`（编号连续，不复用不重排） |
| 发布记录 | commit message + `docs/ADR-AF-001-design.md` 的决策日志（**不**在本文档里堆流水账） |
| 计数类状态 | **不在本文档维护** —— 权威值以 `ctest -N` / `git log` 实测为准 |

## 当前状态指针

- 架构决策与未决项 ⇒ `docs/ADR-AF-001-design.md`（**唯一权威**）
- 能力对齐（Pi 机制清单）⇒ HydraForge `docs/architecture/2026-11-30-coding-agent-phase1-as-built.md` §三.2
- 本仓负责的产品层条目 ⇒ 见 HydraForge 路线图 §六「pi 对齐核心层收官」的 **product** 层
  （#79 键位面 · #80 主题与终端显示 · #81 扩展 UI + #52 的 UI 面）
  ⚠️ **当前不立项** —— 本仓定位是「工程验证」；**触发条件**：本仓定位升级为「正式产品」
  ⇒ 届时**合并成一个提案**（交互面重写：组件模型 + 键位 + 主题 + 扩展 UI），不是 3 个。
