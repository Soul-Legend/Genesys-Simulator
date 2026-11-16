#pragma once
#include "AgentTypes.h"
#include "kernel/simulator/PluginInformation.h"
#include "kernel/simulator/model/ModelDataDefinition.h"

// Persisted template only. Each agent receives its own Values copy on reset.
class AgentWorldModel : public ModelDataDefinition {
  public:
    AgentWorldModel(Model *model, std::string name = "")
        : ModelDataDefinition(model, Util::TypeOf<AgentWorldModel>(), name) {}
    agents::Schema properties;
    static PluginInformation *GetPluginInformation();
    static ModelDataDefinition *NewInstance(Model *, std::string);
    static ModelDataDefinition *LoadInstance(Model *, PersistenceRecord *);

  protected:
    bool _check(std::string &error) override;
    bool _loadInstance(PersistenceRecord *) override;
    void _saveInstance(PersistenceRecord *, bool) override;
};
