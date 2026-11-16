#include "AgentEnvironment.h"
#include "AgentPersistence.h"
#include <set>
AGENT_PLUGIN(AgentEnvironment, ModelDataDefinition)
agents::Result<agents::Values>
AgentEnvironment::resolve(const agents::Values &old,
                          const std::map<std::string, agents::Decision> &decisions) const {
    auto next = old;
    std::set<std::string> writers;
    for (const auto &[agent, decision] : decisions)
        for (const auto &mutation : decision.environment) {
            auto it = properties.find(mutation.key);
            if (it == properties.end() || it->second.policy == agents::UpdatePolicy::ReadOnly ||
                it->second.policy != mutation.operation)
                return std::unexpected(agents::Error{"ENV_POLICY", agent, mutation.key});
            if (mutation.operation == agents::UpdatePolicy::ReplaceExclusive) {
                if (!writers.insert(mutation.key).second)
                    return std::unexpected(agents::Error{"ENV_CONFLICT", agent, mutation.key});
                next.at(mutation.key) = mutation.value;
            } else {
                auto *delta = std::get_if<int64_t>(&mutation.value);
                auto *value = std::get_if<int64_t>(&next.at(mutation.key));
                if (!delta || !value)
                    return std::unexpected(agents::Error{"ENV_TYPE", agent, mutation.key});
                if ((*delta > 0 && *value > std::numeric_limits<int64_t>::max() - *delta) ||
                    (*delta < 0 && *value < std::numeric_limits<int64_t>::min() - *delta))
                    return std::unexpected(agents::Error{"ENV_OVERFLOW", agent, mutation.key});
                *value += *delta;
            }
        }
    auto valid = agents::validate(properties, next);
    if (!valid)
        return std::unexpected(valid.error());
    return next;
}
bool AgentEnvironment::_check(std::string &error) {
    auto result = agents::validate(properties, agents::initialValues(properties));
    for (auto &[key, p] : properties)
        if (p.policy == agents::UpdatePolicy::SumInt64 && p.initial.index() != 0) {
            error += "SumInt64 requires integer: " + key;
            return false;
        }
    if (!result)
        error += result.error().code + ":" + result.error().detail;
    return result.has_value();
}
bool AgentEnvironment::_loadInstance(PersistenceRecord *f) {
    if (!ModelDataDefinition::_loadInstance(f))
        return false;
    properties = agents::loadSchema(f);
    std::string e;
    return _check(e);
}
void AgentEnvironment::_saveInstance(PersistenceRecord *f, bool d) {
    std::string e;
    if (!_check(e))
        throw std::invalid_argument(e);
    ModelDataDefinition::_saveInstance(f, d);
    agents::saveSchema(f, properties);
}
