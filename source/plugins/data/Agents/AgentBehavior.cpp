#include "AgentBehavior.h"
#include "AgentPersistence.h"
AGENT_PLUGIN(NoOpAgentBehavior, AgentBehavior)
bool NoOpAgentBehavior::_loadInstance(PersistenceRecord *f) {
    agents::version(f);
    return ModelDataDefinition::_loadInstance(f);
}
void NoOpAgentBehavior::_saveInstance(PersistenceRecord *f, bool d) {
    ModelDataDefinition::_saveInstance(f, d);
    f->saveField("agentVersion", 1u);
}
