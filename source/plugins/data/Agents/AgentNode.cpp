#include "AgentNode.h"
#include "AgentPersistence.h"
#include "kernel/simulator/model/Model.h"
AGENT_PLUGIN(AgentNode, GraphNode)
void AgentNode::setBehavior(AgentBehavior *b) {
    behavior = b;
    behaviorType = b ? b->getClassname() : "";
    behaviorName = b ? b->getName() : "";
    _attachedDataRemove("Agent.behavior");
    if (b)
        _attachedDataInsert("Agent.behavior", b);
}
void AgentNode::setWorldModel(AgentWorldModel *w) {
    world = w;
    worldName = w ? w->getName() : "";
    _attachedDataRemove("Agent.world");
    if (w)
        _attachedDataInsert("Agent.world", w);
}
bool AgentNode::resolve(std::string &error) {
    if (!behavior)
        setBehavior(dynamic_cast<AgentBehavior *>(
            _parentModel->getDataManager()->getDataDefinition(behaviorType, behaviorName)));
    if (!world)
        setWorldModel(
            dynamic_cast<AgentWorldModel *>(_parentModel->getDataManager()->getDataDefinition(
                Util::TypeOf<AgentWorldModel>(), worldName)));
    if (agentKey.empty() || !behavior || !world || behavior->getParentModel() != _parentModel ||
        world->getParentModel() != _parentModel) {
        error += "Invalid agent references: " + getName();
        return false;
    }
    return ModelDataDefinition::Check(world, error);
}
bool AgentNode::_check(std::string &error) {
    return resolve(error);
}
bool AgentNode::_loadInstance(PersistenceRecord *f) {
    agents::version(f);
    if (!GraphNode::_loadInstance(f))
        return false;
    agentKey = f->loadField("agentKey", std::string(""));
    behaviorType = f->loadField("behaviorType", std::string(""));
    behaviorName = f->loadField("behaviorName", std::string(""));
    worldName = f->loadField("worldName", std::string(""));
    return true;
}
void AgentNode::_saveInstance(PersistenceRecord *f, bool d) {
    std::string error;
    if (!resolve(error))
        throw std::invalid_argument(error);
    GraphNode::_saveInstance(f, d);
    f->saveField("agentVersion", 1u);
    f->saveField("agentKey", agentKey);
    f->saveField("behaviorType", behavior->getClassname());
    f->saveField("behaviorName", behavior->getName());
    f->saveField("worldName", world->getName());
}
