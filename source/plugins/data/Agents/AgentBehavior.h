#pragma once
#include "AgentTypes.h"
#include "kernel/simulator/PluginInformation.h"
#include "kernel/simulator/model/ModelDataDefinition.h"

// Shared, immutable behavior configuration. All mutable memory belongs to world.
class AgentBehavior : public ModelDataDefinition {
  public:
    AgentBehavior(Model *m, std::string type, std::string name)
        : ModelDataDefinition(m, type, name) {}
    virtual agents::Result<agents::Decision> decide(const agents::Observation &) const = 0;
};
class NoOpAgentBehavior : public AgentBehavior {
  public:
    NoOpAgentBehavior(Model *m, std::string name = "")
        : AgentBehavior(m, Util::TypeOf<NoOpAgentBehavior>(), name) {}
    agents::Result<agents::Decision> decide(const agents::Observation &) const override {
        return agents::Decision{};
    }
    static PluginInformation *GetPluginInformation();
    static ModelDataDefinition *NewInstance(Model *, std::string);
    static ModelDataDefinition *LoadInstance(Model *, PersistenceRecord *);

  protected:
    bool _loadInstance(PersistenceRecord *) override;
    void _saveInstance(PersistenceRecord *, bool) override;
};
