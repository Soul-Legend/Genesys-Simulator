#include "AgentChannel.h"
#include "AgentPersistence.h"
#include "kernel/simulator/model/Model.h"
AGENT_PLUGIN(AgentChannel, GraphEdge)
bool AgentChannel::resolve(std::string &error) {
    if (!getSource())
        setSource(dynamic_cast<AgentNode *>(_parentModel->getDataManager()->getDataDefinition(
            Util::TypeOf<AgentNode>(), getSourceNodeName())));
    if (!getDestination())
        setDestination(dynamic_cast<AgentNode *>(_parentModel->getDataManager()->getDataDefinition(
            Util::TypeOf<AgentNode>(), getDestinationNodeName())));
    if (!dynamic_cast<AgentNode *>(getSource()) || !dynamic_cast<AgentNode *>(getDestination()) ||
        getSource() == getDestination() || !isDirected() || hasWeight()) {
        error += "Invalid AgentChannel: " + getName();
        return false;
    }
    _attachedDataInsert("Agent.source", getSource());
    _attachedDataInsert("Agent.destination", getDestination());
    return GraphEdge::_check(error);
}
bool AgentChannel::_check(std::string &error) {
    return resolve(error);
}
bool AgentChannel::_loadInstance(PersistenceRecord *f) {
    agents::version(f);
    return GraphEdge::_loadInstance(f);
}
void AgentChannel::_saveInstance(PersistenceRecord *f, bool d) {
    std::string e;
    if (!resolve(e))
        throw std::invalid_argument(e);
    GraphEdge::_saveInstance(f, d);
    f->saveField("agentVersion", 1u);
}
