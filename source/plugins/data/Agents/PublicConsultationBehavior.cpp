#include "PublicConsultationBehavior.h"
#include "AgentPersistence.h"
AGENT_PLUGIN(PublicConsultationBehavior, AgentBehavior)
bool PublicConsultationBehavior::_loadInstance(PersistenceRecord *f) {
    agents::version(f);
    return ModelDataDefinition::_loadInstance(f);
}
void PublicConsultationBehavior::_saveInstance(PersistenceRecord *f, bool d) {
    ModelDataDefinition::_saveInstance(f, d);
    f->saveField("agentVersion", 1u);
}
agents::Result<agents::Decision>
PublicConsultationBehavior::decide(const agents::Observation &o) const {
    using namespace agents;
    Decision d;
    auto role = std::get<std::string>(o.world.at("role"));
    if (role == "organizer") {
        if (o.round == 1) {
            d.environment.push_back({"open", true, UpdatePolicy::ReplaceExclusive});
            for (auto &neighbor : o.neighbors)
                d.sends.push_back({neighbor, "invite"});
        } else if (std::get<int64_t>(o.environment.at("votes")) == 2 &&
                   std::get<bool>(o.environment.at("open"))) {
            d.environment.push_back({"open", false, UpdatePolicy::ReplaceExclusive});
            auto balance = std::get<int64_t>(o.environment.at("balance"));
            d.environment.push_back({"result",
                                     std::string(balance == 0  ? "tie"
                                                 : balance > 0 ? "yes"
                                                               : "no"),
                                     UpdatePolicy::ReplaceExclusive});
            d.updates["responses"] = int64_t(o.inbox.size());
        }
    } else if (role == "voter") {
        bool invited = false;
        for (auto &msg : o.inbox)
            if (msg.payload == "invite")
                invited = true;
        if (invited && std::get<bool>(o.environment.at("open")) &&
            !std::get<bool>(o.world.at("voted"))) {
            d.updates["voted"] = true;
            d.updates["sent"] = int64_t(1);
            d.environment.push_back({"votes", int64_t(1), UpdatePolicy::SumInt64});
            auto vote = std::get<int64_t>(o.world.at("vote"));
            d.environment.push_back({"balance", vote, UpdatePolicy::SumInt64});
            for (auto &neighbor : o.neighbors)
                d.sends.push_back({neighbor, vote > 0 ? "yes" : "no"});
        }
    } else
        return std::unexpected(Error{"ROLE", o.agentKey, role});
    return d;
}
