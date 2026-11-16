#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace agents {
using Value = std::variant<int64_t, double, bool, std::string>;
using Values = std::map<std::string, Value>;
enum class UpdatePolicy { ReadOnly, SumInt64, ReplaceExclusive };
struct Property {
    Value initial;
    UpdatePolicy policy = UpdatePolicy::ReplaceExclusive;
    std::optional<int64_t> minimum, maximum;
};
using Schema = std::map<std::string, Property>;
struct Error {
    std::string code, agent, detail;
};
template <class T> using Result = std::expected<T, Error>;
struct Message {
    std::string sender, recipient, payload;
    uint64_t sentRound = 0, availableRound = 0, sequence = 0;
    bool operator==(const Message &) const = default;
};
struct Send {
    std::string recipient, payload;
};
struct Mutation {
    std::string key;
    Value value;
    UpdatePolicy operation;
};
struct Decision {
    Values updates;
    std::vector<Mutation> environment;
    std::vector<Send> sends;
};
struct Observation {
    std::string agentKey;
    uint64_t epoch = 0, round = 0;
    double time = 0;
    Values world, environment;
    std::vector<std::string> neighbors;
    std::vector<Message> inbox;
};
struct State {
    uint64_t round = 0;
    std::map<std::string, Values> worlds;
    Values environment;
    std::vector<Message> pending;
    bool operator==(const State &) const = default;
};
struct Limits {
    size_t payloadBytes = 4096, messagesPerRound = 1024;
    size_t pendingBytes = 4 * 1024 * 1024, worldBytes = 16 * 1024;
};
Values initialValues(const Schema &schema);
Result<bool> validate(const Schema &schema, const Values &values);
size_t valueBytes(const Values &values);
} // namespace agents
