#pragma once
#include "AgentBehavior.h"
#include "AgentWorldModel.h"
#include "plugins/data/ModalModel/GraphNode.h"

class AgentNode : public GraphNode {
  public:
    AgentNode(Model *m, std::string name = "")
        : GraphNode(m, name, Util::TypeOf<AgentNode>()), agentKey(name) {}
    std::string agentKey;
    void setBehavior(AgentBehavior *);
    void setWorldModel(AgentWorldModel *);
    AgentBehavior *getBehavior() const {
        return behavior;
    }
    AgentWorldModel *getWorldModel() const {
        return world;
    }
    bool resolve(std::string &);
    bool resolveReferences(std::string &e) override {
        return resolve(e);
    }
    static PluginInformation *GetPluginInformation();
    static ModelDataDefinition *NewInstance(Model *, std::string);
    static ModelDataDefinition *LoadInstance(Model *, PersistenceRecord *);

  protected:
    bool _check(std::string &) override;
    bool _loadInstance(PersistenceRecord *) override;
    void _saveInstance(PersistenceRecord *, bool) override;

  private:
    AgentBehavior *behavior = nullptr;
    AgentWorldModel *world = nullptr;
    std::string behaviorType, behaviorName, worldName;
};
