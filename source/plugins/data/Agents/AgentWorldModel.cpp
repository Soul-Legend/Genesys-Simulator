#include "AgentWorldModel.h"
#include "AgentPersistence.h"
AGENT_PLUGIN(AgentWorldModel, ModelDataDefinition)
bool AgentWorldModel::_check(std::string &error) {
    auto result = agents::validate(properties, agents::initialValues(properties));
    if (!result)
        error += result.error().code + ":" + result.error().detail;
    return result.has_value();
}
bool AgentWorldModel::_loadInstance(PersistenceRecord *f) {
    if (!ModelDataDefinition::_loadInstance(f))
        return false;
    properties = agents::loadSchema(f);
    return true;
}
void AgentWorldModel::_saveInstance(PersistenceRecord *f, bool defaults) {
    std::string error;
    if (!_check(error))
        throw std::invalid_argument(error);
    ModelDataDefinition::_saveInstance(f, defaults);
    agents::saveSchema(f, properties);
}
