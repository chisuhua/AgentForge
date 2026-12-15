# Local LLM (llama.cpp) Integration in AgentForge

> **Status**: 🔍 **PLANNING** — 不是 OpenSpec change, 仅为未来可能的承接项
> **创建日期**: 2026-10-08
> **关联决策**: AgentForge [ADR-AF-001 决策 3](../ADR-AF-001-design.md) (当前 ❌ MVP, 拒绝理由 = 12 工具 stub)
> **关联 HydraForge 资源**:
> - [HydraForge `pdk/llama_engine/`](https://github.com/chisuhua/HydraForge/tree/main/pdk/llama_engine) — 现有骨架 (🟡 PLACEHOLDER stubs)
> - HydraForge ADR-0035 / 0040 / 0042 / 0044 / 0051 — 推理引擎 plugin 抽象设计文档 (维持 HydraForge 侧不动)

---

## 背景

### HydraForge 端现状 (2026-10-08)

`pdk/llama_engine/` 插件在 HydraForge C14 Phase 5 (2026-07-08) 实施,
实施状态 🟡 **编码骨架就绪 + PLACEHOLDER stubs**, 包含:

- 12 个 PDK 工具注册 (4 `inference/engine/*` + 4 `inference/model/*` + 4 C13 架构)
- 4 个 src 文件 (`llama_engine.cpp` / `llama_model.cpp` / `inference_arch.cpp` / `llama_engine_entry.cpp`)
- 依赖外部 llama.cpp 头文件/库 (放在 `external/AgenticLlama/`, 不在 `.gitmodules`)
- 零生产代码运行时引用, 零测试引用
- ALL build 已用 `EXCLUDE_FROM_ALL` 跳过 (commit `befd624`), 显式 `--target hydraforge_llama_engine` 路径仍保留

**结论**: HydraForge 端 llama_engine 处于"骨架冻结"状态, 不再主动维护, **等待下游承接**.

### AgentForge 端现状 (2026-10-08)

AgentForge [ADR-AF-001 决策 3](../ADR-AF-001-design.md) 当前明确选择
**`LLMProviderFactory` + C16 Decorator 链 (OpenAI + Mock)**, 拒绝 llama.cpp
本地推理, 理由为 "需要 `pdk/llama_engine/` 12 工具全部实现 (当前 🟡 stub)".

AgentForge Sprint 24/25 U4 (2026-09-03) baseline 已 ship 2 个 domain agent
(`coding_assistant` + `doc_writer`) + 11/11 test pass, 当前演进路径走
OpenAI / Claude / Gemini 等云端 provider (ADR-AF-001 决策 3 演进路径表).

### 跨项目事实

- AgentForge 通过 **SDK 安装包 + `find_package(hydraforge)`** 消费 HydraForge
  （⚠️ **2026-12-15 订正**：原文写「通过 `FetchContent` 拉 HydraForge pinned commit
  (2026-09-03 baseline `f106c97`)」—— 该接入方式已被 ADR-AF-001 **决策 8** 取代；
  pin SHA 那套机制已不再使用）。
- HydraForge 不会主动推进本地推理实现 (当前优先级低, 由 C16 Decorator 链 + 云端 provider 覆盖).
- 本 plan 描述"**如果**未来 AgentForge 需要本地 LLM, 如何承接", 不承诺启动时间.

---

## 启动条件 (何时实施本 plan)

以下任一条件触发时, 在 AgentForge 端启动 OpenSpec change:

| 条件 | 说明 |
|------|------|
| **C-1** | AgentForge 出现"云端 API 不可用 / 网络受限 / 数据本地化"的真实用户场景 (e.g. air-gapped 部署) |
| **C-2** | AgentForge 需要支持 < 1B 参数的 edge 模型 (云端 API 成本不经济) |
| **C-3** | HydraForge 侧 `pdk/llama_engine/` 由其他项目 (非 AgentForge) 推动完成 stub → 完整实现 |
| **C-4** | 用户明确要求 AgentForge 支持本地 LLM |

**当前 (2026-10-08) 4 个条件全部不满足** — AgentForge 没有本地推理需求, Mock LLM + OpenAI 已覆盖所有测试场景.

---

## 范围草案 (如果启动)

### 步骤 1: 决策 HydraForge `pdk/llama_engine/` 处置

- **选项 A (推荐)**: HydraForge 端将 4 src 文件 + CMakeLists + README 整体迁到 AgentForge
  - HydraForge 删除 `pdk/llama_engine/` 目录
  - HydraForge ADR 0035/0040/0042/0044/0051 加 supersede 指针到 AgentForge
  - **风险**: HydraForge 失去"推理引擎 plugin 抽象"的可选实现, 抽象本身仍保留在 `include/agenticdsl/contract/`
- **选项 B**: HydraForge 保留目录, AgentForge 通过 FetchContent 拉过去 (但当前 `EXCLUDE_FROM_ALL` 配置下, 拉过去也不构建)
  - **风险**: HydraForge 仓库里有死代码, 但 ADR 历史完整
- **选项 C**: HydraForge 保留目录 + AgentForge 在 `vendor/` 重新复制一份
  - **风险**: 维护负担 (两个副本不同步)

**推荐 A**, 但需要先评估 HydraForge ADR 是否真的"无引用":

```bash
# 验证 HydraForge 侧无运行时引用 (2026-10-08 状态: 已验证零引用)
grep -rn "hydraforge_llama_engine\|llama_engine\.so" --include="*.cpp" --include="*.h" src/ tests/ examples/
```

### 步骤 2: AgentForge 集成路径

- **集成方式**: 跟随 ADR-AF-001 决策 3 现有模式, 走 `LLMProviderFactory` 抽象
  - AgentForge 不直连 llama.cpp, 而是通过 `agenticdsl::LLMProviderFactory::create("llama-cpp")` 获得 provider
  - 这要求 HydraForge `LLMProviderFactory` 接受 `"llama-cpp"` provider name
  - 实现位置: HydraForge 侧 `src/common/llm/` (新增 `LlamaCppProvider` 类), 而非 `pdk/llama_engine/`
- **架构上**: `pdk/llama_engine/` 的 12 工具 (engine/model/arch) 重新定位为"独立于 provider 的推理元数据工具", 与 `LlamaCppProvider` 解耦

### 步骤 3: 测试策略

- **Hermetic env**: AgentForge 测试用 mock llama.cpp server (per AGENTS.md §HERMETIC_HOME 模式)
- **真实集成**: 仅在 `must_realllm` tag 下跑, CI skip (per `tests/AGENTS.md`)
- **12 工具覆盖率**: 全部 PASS 之前, 不得 ship

### 步骤 4: 文档同步

- ADR-AF-001 决策 3 演进路径表更新: 加 "Sprint N: local LLM support via HydraForge `LlamaCppProvider`"
- HydraForge ADR 0035/0040/0042/0044/0051 加 supersede 指针 (如果步骤 1 选 A)
- AGENTS.md (HydraForge) Recent Changes 加 entry
- AGENTS.md (AgentForge) Recent Changes 加 entry

---

## 不做什么 (本 plan 明确排除)

- ❌ **不在 AgentForge 实施 OpenSpec change 现在** (启动条件不满足)
- ❌ **不动 HydraForge ADR 0035/0040/0042/0044/0051** (这些 ADR 描述 HydraForge 抽象, 不是 AgentForge 责任)
- ❌ **不复用 HydraForge `pdk/llama_engine/` 现有 PLACEHOLDER stub 代码** (骨架价值低, 重写优于迁骨架)
- ❌ **不在 AgentForge 引入直接 llama.cpp 依赖** (违反 ADR-AF-001 决策 3 "绕开 ILLMProvider 抽象 = 浪费 HydraForge 投资" 原则)
- ❌ **不阻塞 AgentForge 现有 Sprint 25-29+ 演进** (Sprint 26-29 roadmap 全部不依赖本 plan)

---

## 风险与缓解

| 风险 | 影响 | 缓解 |
|------|------|------|
| HydraForge `LLMProviderFactory` API 变更 | 破坏 AgentForge 集成 | 跟随 HydraForge C16 Decorator 链 ABI 稳定策略 (ADR-0021 §3.5) |
| llama.cpp API 频繁变更 | 升级成本高 | vendor 固定 commit (HydraForge 已用此模式 for httplib) |
| AgentForge 用户本地硬件不支持 | 体验差 | 默认云端, 本地作为 opt-in flag (类似 `--real-llm`) |
| HydraForge 端 stub 长期不实现 | AgentForge 启动本 plan 时缺地基 | 启动时若发现 stub 仍 🟡, 改为 AgentForge 端新写完整实现 (不依赖 HydraForge 端任何 llama 代码) |

---

## 参考资料

- AgentForge [ADR-AF-001](../ADR-AF-001-design.md) 决策 3
- AgentForge [README.md](../../README.md) 演进路径表
- HydraForge [`pdk/llama_engine/`](https://github.com/chisuhua/HydraForge/tree/main/pdk/llama_engine) (现有 stub, 已 EXCLUDE_FROM_ALL)
- HydraForge ADR-0035 / 0040 / 0042 / 0044 / 0051 (推理引擎 plugin 抽象)
- HydraForge `include/agenticdsl/contract/illm_provider.h` (ILLMProvider 抽象)
- HydraForge `src/common/llm/llm_provider_factory.cpp` (LLMProviderFactory 实现)

---

## 变更记录

| 日期 | 变更 | 作者 |
|------|------|------|
| 2026-10-08 | 创建本 plan, 状态 🔍 PLANNING (启动条件未满足) | Sisyphus (HydraForge Solo Dev 助手) |
