// tests/test_hydraforge_consumption.cpp
//
// **第一次真实消费**的守卫（Phase 5，2026-12-14）。
//
// 这个用例存在的理由：HydraForge 的 PDK 已 ship 很久，但此前**没有任何真实下游
// 消费者**验证「PDK 制品能不能在另一个仓里装配起来并跑通」。AgentForge 那 11 个
// hermetic 用例全部只碰自有 mock ⇒ 它们绿着，Pdk 的消费面其实从未被验证。
//
// 判据（缺一条就说明"消费"没真发生）：
//  ① `runtime_ready()` 为真 —— 真的构造出了 `hydraforge::pdk::ChatSession`；
//  ② `has_tool("af_probe")` 为真 —— PDK `DECLARE_TOOL` 产出的制品真的落进了
//     运行时 `IToolRegistry`（而不是只存在于头文件里）；
//  ③ 两个 mock agent 仍在 —— 真消费不该破坏既有双 agent baseline。
//
// 仅在 `AGENTFORGE_WITH_HYDRAFORGE=ON` 时编译/注册（CMake 侧控制）。

#include <catch2/catch_test_macros.hpp>

#include "agentforge/hydraforge_client.h"

TEST_CASE("HydraForge SDK is actually assembled into the client",
          "[hydraforge][consumption]") {
    auto& client = agentforge::HydraForgeClient::instance();

    // ① + ③：装配成功且不破坏既有 baseline
    REQUIRE(client.initialize());
    REQUIRE(client.runtime_ready());
    REQUIRE(client.agent_count() == 2);
    REQUIRE(client.has_agent("coding_assistant"));
    REQUIRE(client.has_agent("doc_writer"));

    // ②：PDK 宏产出的工具落到了真实注册表
    REQUIRE(client.has_tool("af_probe"));
}

TEST_CASE("initialize() is idempotent", "[hydraforge][consumption]") {
    auto& client = agentforge::HydraForgeClient::instance();
    REQUIRE(client.initialize());
    REQUIRE(client.initialize());
    REQUIRE(client.agent_count() == 2);
    // 幂等：二次 initialize 不应再装配一套运行时（否则会泄漏 / 重复注册）
    REQUIRE(client.runtime_ready());
    REQUIRE(client.has_tool("af_probe"));
}
