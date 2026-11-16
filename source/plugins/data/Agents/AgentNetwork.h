#pragma once
#include "AgentChannel.h"
#include "AgentRuntime.h"
#include "plugins/data/ModalModel/DirectedGraphNetwork.h"

class AgentNetwork : public DirectedGraphNetwork {
  public:
    AgentNetwork(Model *, std::string name = "");
    ~AgentNetwork() override;
    void setEnvironment(AgentEnvironment *);
    AgentEnvironment *getEnvironment() const {
        return environment;
    }
    bool addNode(GraphNode *) override;
    bool addEdge(GraphEdge *) override;
    bool removeNode(GraphNode *) override;
    bool removeEdge(GraphEdge *) override;
    bool resolveReferences(std::string &) override;
    const agents::State &state() const;
    bool valid() const {
        return healthy && (!runtime || runtime->valid);
    }
    std::string status() const;
    const agents::Error &error() const {
        return lastError;
    }
    uint64_t getEpoch() const {
        return epoch;
    }
    agents::Limits limits;
    // Observer is called only after a complete state is published. It may throw.
    std::function<void(const agents::State &)> record;
    static PluginInformation *GetPluginInformation();
    static ModelDataDefinition *NewInstance(Model *, std::string);
    static ModelDataDefinition *LoadInstance(Model *, PersistenceRecord *);

  protected:
    bool _check(std::string &) override;
    void _initBetweenReplications() override;
    agents::Routes routes() const;
    NetworkActivationResult _activate(const NetworkActivationFrame &) override;
    bool _loadInstance(PersistenceRecord *) override;
    void _saveInstance(PersistenceRecord *, bool) override;

  private:
    bool editable() const;
    std::string signature() const;
    void fail(const agents::Error &);
    AgentEnvironment *environment = nullptr;
    std::string environmentName;
    std::vector<std::string> nodeNames, channelNames;
    uint64_t epoch = 0;
    std::unique_ptr<agents::Runtime> runtime;
    std::string frozen;
    agents::Error lastError;
    SimulationResponse *validResponse = nullptr;
    void registerResponse();
    bool healthy = true;
    std::shared_ptr<std::string> lifecycle = std::make_shared<std::string>("READY");
};
