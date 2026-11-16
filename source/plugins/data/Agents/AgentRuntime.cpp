#include "AgentRuntime.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace agents {
Runtime::Runtime(const std::vector<AgentNode *> &nodes, const AgentEnvironment &env, Routes routes,
                 Limits limits, uint64_t epoch)
    : environment(env), routes(std::move(routes)), limits(limits), epoch(epoch),
      published(std::make_unique<State>()) {
    for (auto *node : nodes) {
        if (!node || !node->getBehavior() || !node->getWorldModel() || node->agentKey.empty() ||
            agents.contains(node->agentKey))
            throw std::invalid_argument("Invalid runtime agent");
        auto schema = node->getWorldModel()->properties;
        auto world = initialValues(schema);
        if (!validate(schema, world) || valueBytes(world) > limits.worldBytes)
            throw std::invalid_argument("Invalid initial world");
        agents.emplace(node->agentKey, Agent{node->getBehavior(), schema});
        published->worlds.emplace(node->agentKey, std::move(world));
    }
    published->environment = initialValues(env.properties);
    if (!validate(env.properties, published->environment))
        throw std::invalid_argument("Invalid initial environment");
}
Result<bool> Runtime::step(double time, bool reverseEvaluation) {
    if (!valid)
        return std::unexpected(lastError);
    if (stepping) {
        valid = false;
        lastError = {"REENTRY", "", "Round already active"};
        return std::unexpected(lastError);
    }
    stepping = true;
    ++attempts;
    auto fail = [&](Error error) -> Result<bool> {
        valid = false;
        lastError = std::move(error);
        stepping = false;
        return std::unexpected(lastError);
    };
    std::string current;
    try {
        if (!std::isfinite(time) || published->round == std::numeric_limits<uint64_t>::max() - 1)
            return fail({"ROUND", "", "Invalid context"});
        auto next = std::make_unique<State>(*published);
        next->round = published->round + 1;
        std::vector<std::string> order;
        for (auto &[key, agent] : agents)
            order.push_back(key);
        if (reverseEvaluation)
            std::reverse(order.begin(), order.end());
        std::map<std::string, Decision> decisions;
        for (auto &key : order) {
            current = key;
            auto &agent = agents.at(key);
            Observation view{key,
                             epoch,
                             next->round,
                             time,
                             published->worlds.at(key),
                             environment.observe(published->environment, key)};
            for (auto &route : routes)
                if (route.first == key)
                    view.neighbors.push_back(route.second);
            for (auto &message : published->pending)
                if (message.recipient == key && message.availableRound == next->round)
                    view.inbox.push_back(message);
            auto decision = agent.behavior->decide(view);
            if (!decision) {
                auto error = decision.error();
                error.agent = key;
                return fail(error);
            }
            if (!valid)
                return fail(lastError); // A nested activation may have invalidated this attempt.
            auto &world = next->worlds.at(key);
            for (auto &[property, value] : decision->updates) {
                if (!world.contains(property))
                    return fail({"WORLD_PROPERTY", key, property});
                world.at(property) = value;
            }
            auto validWorld = validate(agent.schema, world);
            if (!validWorld) {
                auto error = validWorld.error();
                error.agent = key;
                return fail(error);
            }
            if (valueBytes(world) > limits.worldBytes)
                return fail({"WORLD_LIMIT", key, "Private world too large"});
            decisions.emplace(key, std::move(*decision));
        }
        auto env = environment.resolve(published->environment, decisions);
        if (!env)
            return fail(env.error());
        next->environment = std::move(*env);
        auto messages = MessageBroker::prepare(next->round, decisions, routes, limits);
        if (!messages)
            return fail(messages.error());
        next->pending = std::move(*messages);
        published.swap(next); // No-throw publication of the entire round.
        if (record)
            record(*published);
        stepping = false;
        return true;
    } catch (const std::exception &e) {
        return fail({"EXCEPTION", current, e.what()});
    } catch (...) {
        return fail({"EXCEPTION", current, "Unknown exception"});
    }
}
} // namespace agents
