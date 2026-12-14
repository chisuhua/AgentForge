// HydraForgeClient implementation
//
// 2026-12-14 (Phase 5) — 第一次**真实消费** HydraForge：
//   此前 `HydraForgeClient` 是纯 mock（零 hydraforge include）。现在当以
//   `find_package(hydraforge)` 构建时，`initialize()` 会真的构造
//     DSLEngine → InMemoryBus → ToolRegistry → ChatSession
//   并把一个由 PDK `DECLARE_TOOL` 声明的工具注册进真实的 `IToolRegistry`。
//
// 这正好回答 HydraForge README 里的那句「PDK 已 ship 但没有真实下游消费者
// 验证 PDK 能否驱动应用」—— 从本 commit 起，有。

#include "agentforge/hydraforge_client.h"

#include "agentforge/agents/agent_interface.h"
#include "agentforge/agents/coding_assistant.h"
#include "agentforge/agents/doc_writer.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

#if AGENTFORGE_WITH_HYDRAFORGE
#include <agenticdsl/contract/inmemory_bus.h>
#include <agenticdsl/contract/itool_registry.h>
#include <agenticdsl/pdk/chat_session.h>
#include <agenticdsl/pdk/tool_macros.h>
#include <common/tools/registry.h>
#include <core/engine.h>

#include <cstdlib>
#include <vector>
#endif

namespace agentforge {

#if AGENTFORGE_WITH_HYDRAFORGE
namespace {

// 由 PDK 宏声明的工具：证明「PDK 制品 → 真实运行时可调用」这一段是通的。
// 宏同时产出 `tool_spec_af_probe`（ToolSpec，含 ToolMetadata）与
// `tool_handler_af_probe`（nlohmann::json(json)），后者签名与
// `IToolRegistry::register_tool_function_json` 的 ToolFuncJson 完全一致。
DECLARE_TOOL(af_probe, "AgentForge consumption probe", ReadOnly, "always",
             return __pdk_args;)

}  // namespace
#endif

struct HydraForgeClient::Impl {
    std::mutex lifecycle_mutex_;
    std::atomic<bool> session_active_{false};
    std::atomic<bool> initialized_{false};
    std::unordered_map<std::string, std::unique_ptr<IAgent>> agents_;

#if AGENTFORGE_WITH_HYDRAFORGE
    // 顺序即依赖：engine → bus/tools → session（session 只持有裸指针，所以前两者必须先活）。
    std::unique_ptr<agenticdsl::DSLEngine> engine_;
    std::shared_ptr<agenticdsl::IInteractionBus> bus_;
    std::shared_ptr<agenticdsl::ToolRegistry> tools_;
    std::unique_ptr<hydraforge::pdk::ChatSession> session_;
    bool runtime_ready_ = false;
#endif
};

HydraForgeClient::HydraForgeClient()
    : impl_(std::make_unique<Impl>()) {}

HydraForgeClient::~HydraForgeClient() = default;

bool HydraForgeClient::initialize() {
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);
    if (impl_->initialized_.load()) {
        return true;
    }

    impl_->agents_.clear();
    impl_->agents_.emplace(
        CodingAssistantAgent::kAgentId,
        std::make_unique<CodingAssistantAgent>()
    );
    impl_->agents_.emplace(
        DocWriterAgent::kAgentId,
        std::make_unique<DocWriterAgent>()
    );

#if AGENTFORGE_WITH_HYDRAFORGE
    try {
        // 1. 引擎（空图：本阶段只验证装配与工具通路，不跑 DSL 工作流）
        impl_->engine_ = std::make_unique<agenticdsl::DSLEngine>(
            std::vector<agenticdsl::ParsedGraph>{});

        // 2. 事件总线 + 工具注册表
        impl_->bus_ = std::make_shared<agenticdsl::InMemoryBus>();
        impl_->tools_ = std::make_shared<agenticdsl::ToolRegistry>();

        // 3. 把 PDK 宏产出的制品注册进**真实的**注册表
        //    （`register_tool_function_json` 是 IToolRegistry 的默认实现，与工具宏配套）
        impl_->tools_->register_tool_function_json(
            tool_spec_af_probe.name,
            tool_spec_af_probe.metadata,
            tool_handler_af_probe);

        // 4. 多轮对话编排器 —— fail-safe 默认值原样沿用：
        //    provider="mock" / enable_turn_loop=false / enable_input_thread=false /
        //    enable_transcript=false。persist_dir 指到临时目录，避免污染 $HOME。
        hydraforge::pdk::AgentConfig agent_cfg;   // provider=mock, model=test
        hydraforge::pdk::SessionConfig session_cfg;
        if (const char* tmp = std::getenv("TMPDIR")) {
            session_cfg.persist_dir = std::string(tmp) + "/agentforge-sessions/";
        } else {
            session_cfg.persist_dir = "/tmp/agentforge-sessions/";
        }

        impl_->session_ = std::make_unique<hydraforge::pdk::ChatSession>(
            impl_->engine_.get(),
            impl_->bus_,
            impl_->tools_.get(),
            agent_cfg,
            session_cfg);

        impl_->runtime_ready_ = true;
    } catch (const std::exception&) {
        // 装配失败不阻断 mock 路径：runtime_ready() 会如实报 false，
        // 测试据此区分「真消费成功」与「只跑了 mock」。
        impl_->runtime_ready_ = false;
        impl_->session_.reset();
    }
#endif

    impl_->initialized_.store(true);
    return true;
}

bool HydraForgeClient::start_session(const std::string& /*user_input*/) {
    if (!impl_->initialized_.load()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);
    impl_->session_active_.store(true);
    return true;
}

void HydraForgeClient::stop_session() {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);
    impl_->session_active_.store(false);
}

bool HydraForgeClient::session_active() const {
    if (!impl_) return false;
    return impl_->session_active_.load();
}

bool HydraForgeClient::has_agent(const std::string& agent_id) const {
    if (!impl_) return false;
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);
    return impl_->agents_.count(agent_id) > 0;
}

size_t HydraForgeClient::agent_count() const {
    if (!impl_) return 0;
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);
    return impl_->agents_.size();
}

std::vector<std::string> HydraForgeClient::list_agents() const {
    std::vector<std::string> ids;
    if (!impl_) return ids;
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);
    ids.reserve(impl_->agents_.size());
    for (const auto& [id, _] : impl_->agents_) {
        ids.push_back(id);
    }
    return ids;
}

bool HydraForgeClient::runtime_ready() const {
#if AGENTFORGE_WITH_HYDRAFORGE
    if (!impl_) return false;
    return impl_->runtime_ready_;
#else
    return false;
#endif
}

bool HydraForgeClient::has_tool(const std::string& name) const {
#if AGENTFORGE_WITH_HYDRAFORGE
    if (!impl_ || !impl_->tools_) return false;
    for (const auto& [tool_name, _meta] : impl_->tools_->list_metadata()) {
        if (tool_name == name) return true;
    }
    return false;
#else
    (void)name;
    return false;
#endif
}

std::string HydraForgeClient::run_agent(const std::string& agent_id, const std::string& input) {
    if (!impl_) return R"({"success":false,"error":"client not initialized"})";
    std::lock_guard<std::mutex> lock(impl_->lifecycle_mutex_);

    auto it = impl_->agents_.find(agent_id);
    if (it == impl_->agents_.end()) {
        return R"({"success":false,"error":"unknown agent"})";
    }

    try {
        return it->second->run(input);
    } catch (...) {
        return R"({"success":false,"error":"agent threw exception"})";
    }
}

HydraForgeClient& HydraForgeClient::instance() {
    static HydraForgeClient client;
    return client;
}

} // namespace agentforge
