#pragma once
#include "AgentTypes.h"
#include <set>
namespace agents {
using Routes = std::set<std::pair<std::string, std::string>>;
class MessageBroker {
  public:
    static Result<std::vector<Message>> prepare(uint64_t round,
                                                const std::map<std::string, Decision> &decisions,
                                                const Routes &routes, const Limits &limits);
};
} // namespace agents
