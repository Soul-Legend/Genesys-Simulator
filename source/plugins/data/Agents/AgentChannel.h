#pragma once
#include "AgentNode.h"
#include "plugins/data/ModalModel/GraphEdge.h"
class AgentChannel : public GraphEdge {
  public:
    AgentChannel(Model *m, std::string name = "")
        : GraphEdge(m, name, Util::TypeOf<AgentChannel>()) {
        setDirected(true);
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
};
