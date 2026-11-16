#pragma once
#include "AgentTypes.h"
#include "kernel/simulator/Persistence.h"
#include "kernel/simulator/PluginInformation.h"
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace agents {
std::string encode(const Value &value);
Value decode(unsigned type, const std::string &text);
void saveSchema(PersistenceRecord *fields, const Schema &schema);
Schema loadSchema(PersistenceRecord *fields);
inline void version(PersistenceRecord *fields) {
    if (fields->loadField("agentVersion", std::string("")) != "1")
        throw std::invalid_argument("Unsupported agentVersion");
}
inline unsigned unsignedField(PersistenceRecord *fields, const std::string &key,
                              unsigned fallback) {
    auto value = std::get<int64_t>(decode(0, fields->loadField(key, std::to_string(fallback))));
    if (value < 0 || value > std::numeric_limits<unsigned>::max())
        throw std::invalid_argument("Invalid unsigned field: " + key);
    return static_cast<unsigned>(value);
}
} // namespace agents
// Each concrete type supplies the protected persistence contract. Failed factories
// deregister their partially constructed object instead of accepting default state.
#define AGENT_PLUGIN(Type, Base)                                                                   \
    ModelDataDefinition *Type::NewInstance(Model *m, std::string n) {                              \
        return new Type(m, n);                                                                     \
    }                                                                                              \
    ModelDataDefinition *Type::LoadInstance(Model *m, PersistenceRecord *f) {                      \
        auto *object = new Type(m);                                                                \
        try {                                                                                      \
            if (object->_loadInstance(f))                                                          \
                return object;                                                                     \
        } catch (const std::exception &e) {                                                        \
            object->traceError(e.what());                                                          \
        }                                                                                          \
        delete object;                                                                             \
        return nullptr;                                                                            \
    }                                                                                              \
    PluginInformation *Type::GetPluginInformation() {                                              \
        auto *info =                                                                               \
            new PluginInformation(Util::TypeOf<Type>(), &Type::LoadInstance, &Type::NewInstance);  \
        info->setCategory("Agents");                                                               \
        info->setRequiresCompleteLoad(true);                                                       \
        info->setDataDefinitionBaseTypeName(Util::TypeOf<Base>());                                 \
        return info;                                                                               \
    }
