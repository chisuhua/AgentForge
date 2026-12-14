// AgentForge entry point
//
// 2026-12-14 (Phase 5)：从「Sprint 24 Day 2 骨架」升级为**真实 HydraForge 消费者**。
// 本入口现在会真的调用 initialize()，由它构造
//   DSLEngine → InMemoryBus → ToolRegistry → ChatSession
// 并把一个由 PDK `DECLARE_TOOL` 声明的工具注册进真实注册表。
//
// 何时换 TUI：`vendor/ftxui` 已经是**可链接的库**（screen / dom / component），
// 当前入口仍是纯文本 —— TUI 骨架属下一步，不在 Phase 5 的范围。
//
// See:
//   - include/agentforge/hydraforge_client.h   (client + 真实消费的可观测面)
//   - docs/ADR-AF-001-design.md                (架构决策，含 2026-12-14 修订)
//   - HydraForge docs/proposals/implementation/agentforge-mvp-blueprint.md

#include <iostream>

#include "agentforge/hydraforge_client.h"

int main() {
    auto& client = agentforge::HydraForgeClient::instance();

    if (!client.initialize()) {
        std::cerr << "AgentForge: initialize() failed\n";
        return 1;
    }

    std::cout << "AgentForge " << AGENTFORGE_VERSION << "\n"
              << "  agents: " << client.agent_count() << "\n"
              << "  HydraForge runtime: "
              << (client.runtime_ready() ? "assembled (ChatSession)" : "not linked") << "\n"
              << "  probe tool registered: "
              << (client.has_tool("af_probe") ? "yes" : "no") << "\n";

    // Phase 5 到此为止：装配 + 工具通路已通。TUI 与真实 LLM 调用属后续阶段。
    return 0;
}
