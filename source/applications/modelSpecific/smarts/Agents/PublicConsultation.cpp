#include "PublicConsultation.h"
#include "kernel/simulator/Simulator.h"
#include "kernel/simulator/model/Model.h"
#include "plugins/components/DiscreteProcessing/SourceSink/Create.h"
#include "plugins/components/DiscreteProcessing/SourceSink/Dispose.h"
#include "plugins/components/ModalModel/ModalModel.h"
#include "plugins/data/Agents/AgentNetwork.h"
#include "plugins/data/Agents/PublicConsultationBehavior.h"

void registerPublicConsultationPlugins(Simulator &simulator) {
    for (const auto *name :
         {"defaultnetwork.so", "graphnetwork.so", "directedgraphnetwork.so", "graphnode.so",
          "graphedge.so", "agentworldmodel.so", "agentnode.so", "agentchannel.so",
          "agentenvironment.so", "agentnetwork.so", "noopagentbehavior.so",
          "publicconsultationbehavior.so", "create.so", "ModalModel.so", "dispose.so"}) {
        if (!simulator.getPluginManager()->insert(name))
            throw std::runtime_error(std::string("Cannot register example plugin: ") + name);
    }
}
AgentNetwork *buildPublicConsultation(Model *model) {
    registerPublicConsultationPlugins(*model->getParentSimulator());
    using namespace agents;
    auto *network = new AgentNetwork(model, "Consultation");
    auto *env = new AgentEnvironment(model, "Consultation.Environment");
    env->properties = {{"open", {false}},
                       {"votes", {int64_t(0), UpdatePolicy::SumInt64, 0, 2}},
                       {"balance", {int64_t(0), UpdatePolicy::SumInt64, -2, 2}},
                       {"result", {std::string("pending")}}};
    network->setEnvironment(env);
    auto *behavior = new PublicConsultationBehavior(model, "Consultation.Rules");
    std::map<std::string, AgentNode *> nodes;
    for (auto key : {"O", "A", "B"}) {
        auto *world = new AgentWorldModel(model, std::string("Consultation.World.") + key);
        world->properties = {
            {"role", {std::string(key == std::string("O") ? "organizer" : "voter")}},
            {"vote", {int64_t(key == std::string("A") ? 1 : -1)}},
            {"voted", {false}},
            {"sent", {int64_t(0)}},
            {"responses", {int64_t(0)}}};
        auto *node = new AgentNode(model, std::string("Consultation.Agent.") + key);
        node->agentKey = key;
        node->setWorldModel(world);
        node->setBehavior(behavior);
        network->addNode(node);
        nodes[key] = node;
    }
    for (auto key : {"A", "B"})
        for (bool outbound : {false, true}) {
            auto from = outbound ? "O" : key, to = outbound ? key : "O";
            auto *channel =
                new AgentChannel(model, std::string("Consultation.Channel.") + from + to);
            channel->setSource(nodes.at(from));
            channel->setDestination(nodes.at(to));
            network->addEdge(channel);
        }
    auto *create = new Create(model, "RoundTrigger");
    create->setEntityTypeName("RoundToken");
    create->setTimeBetweenCreationsExpression("1");
    create->setMaxCreations(4);
    auto *modal = new ModalModel(model, "Agents");
    modal->setNetwork(network);
    modal->setInputBinding(0, "1");
    modal->setOutputBinding(0, "AgentRound");
    auto *dispose = new Dispose(model, "Done");
    create->getConnectionManager()->insert(modal);
    modal->getConnectionManager()->insert(dispose);
    model->getSimulation()->setReplicationLength(5);
    model->getSimulation()->setShowReportsAfterReplication(false);
    model->getSimulation()->setShowReportsAfterSimulation(false);
    return network;
}
