#pragma once
#include "AgentWorldModel.h"

// Definition of shared properties; mutable values live in the network State.
class AgentEnvironment : public ModelDataDefinition {
  public:
    AgentEnvironment(Model *m, std::string name = "")
        : ModelDataDefinition(m, Util::TypeOf<AgentEnvironment>(), name) {}
    agents::Schema properties;
    virtual agents::Values observe(const agents::Values &state, const std::string &) const {
        return state;
    }
    virtual agents::Result<agents::Values>
    resolve(const agents::Values &, const std::map<std::string, agents::Decision> &) const;
    static PluginInformation *GetPluginInformation();
    static ModelDataDefinition *NewInstance(Model *, std::string);
    static ModelDataDefinition *LoadInstance(Model *, PersistenceRecord *);

  protected:
    bool _check(std::string &) override;
    bool _loadInstance(PersistenceRecord *) override;
    void _saveInstance(PersistenceRecord *, bool) override;
};
