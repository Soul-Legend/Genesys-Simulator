#pragma once
#include "AgentEnvironment.h"
#include "AgentMessageBroker.h"
#include "AgentNode.h"
#include <functional>
#include <memory>

namespace agents {
// No calendar, Entity, or mutable plugin state: a round prepares a new value.
class Runtime {
  public:
    Runtime(const std::vector<AgentNode *> &, const AgentEnvironment &, Routes, Limits,
            uint64_t epoch);
    const State &state() const {
        return *published;
    }
    Result<bool> step(double time, bool reverseEvaluation = false);
    // Invoked after publication. A throwing observer invalidates the experiment.
    std::function<void(const State &)> record;
    bool valid = true;
    uint64_t attempts = 0;
    Error lastError;

  private:
    struct Agent {
        const AgentBehavior *behavior;
        Schema schema;
    };
    std::map<std::string, Agent> agents;
    const AgentEnvironment &environment;
    Routes routes;
    Limits limits;
    uint64_t epoch;
    bool stepping = false;
    std::unique_ptr<State> published;
};
} // namespace agents
