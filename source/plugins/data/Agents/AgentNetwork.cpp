#include "AgentNetwork.h"
#include "AgentPersistence.h"
#include "kernel/simulator/Simulator.h"
#include "kernel/simulator/model/Model.h"
#include <sstream>
AGENT_PLUGIN(AgentNetwork, DirectedGraphNetwork)

AgentNetwork::AgentNetwork(Model *m, std::string name)
    : DirectedGraphNetwork(m, name, Util::TypeOf<AgentNetwork>()) {
    addInputPort("tick");
    addOutputPort("completed");
    registerResponse();
    std::weak_ptr<std::string> weak = lifecycle;
    m->getOnEventManager()->observeReplicationEnd([weak](SimulationEvent *e) {
        if (auto status = weak.lock(); status && *status != "FAILED")
            *status = e->isStopRequested() ? "INTERRUPTED" : "COMPLETE";
    });
    m->getOnEventManager()->observeSimulationEnd([weak](SimulationEvent *) {
        if (auto status = weak.lock(); status && *status == "RUNNING")
            *status = "INTERRUPTED";
    });
}
AgentNetwork::~AgentNetwork() {
    _parentModel->getResponses()->remove(validResponse);
    delete validResponse;
}
void AgentNetwork::registerResponse() {
    if (validResponse) {
        _parentModel->getResponses()->remove(validResponse);
        delete validResponse;
        validResponse = nullptr;
    }
    validResponse = new SimulationResponseDouble([this] { return valid() ? 1.0 : 0.0; },
                                                 getClassname(), getName(), "ABM.valid");
    _parentModel->getResponses()->insert(validResponse);
}
bool AgentNetwork::editable() const {
    return !runtime && !_parentModel->getSimulation()->isRunning() &&
           !_parentModel->getSimulation()->isPaused();
}
void AgentNetwork::setEnvironment(AgentEnvironment *env) {
    if (!editable())
        throw std::logic_error("Stop and reload the model before editing agents");
    environment = env;
    environmentName = env ? env->getName() : "";
    _attachedDataRemove("Agent.environment");
    if (env)
        _attachedDataInsert("Agent.environment", env);
}
bool AgentNetwork::addNode(GraphNode *n) {
    return editable() && dynamic_cast<AgentNode *>(n) && n->getParentModel() == _parentModel &&
           (n->getLevel() == 0 || n->getLevel() == getId()) && GraphNetwork::addNode(n);
}
bool AgentNetwork::addEdge(GraphEdge *e) {
    return editable() && dynamic_cast<AgentChannel *>(e) && e->getParentModel() == _parentModel &&
           (e->getLevel() == 0 || e->getLevel() == getId()) && GraphNetwork::addEdge(e);
}
bool AgentNetwork::removeNode(GraphNode *n) {
    return editable() && GraphNetwork::removeNode(n);
}
bool AgentNetwork::removeEdge(GraphEdge *e) {
    return editable() && GraphNetwork::removeEdge(e);
}
agents::Routes AgentNetwork::routes() const {
    agents::Routes out;
    for (auto *edge : getEdges())
        out.emplace(static_cast<AgentNode *>(edge->getSource())->agentKey,
                    static_cast<AgentNode *>(edge->getDestination())->agentKey);
    return out;
}
bool AgentNetwork::resolveReferences(std::string &error) {
    if (!environment) {
        auto *env =
            dynamic_cast<AgentEnvironment *>(_parentModel->getDataManager()->getDataDefinition(
                Util::TypeOf<AgentEnvironment>(), environmentName));
        if (!env) {
            error += "Missing AgentEnvironment: " + environmentName;
            return false;
        }
        setEnvironment(env);
    }
    for (const auto &name : nodeNames) {
        auto *n = dynamic_cast<AgentNode *>(
            _parentModel->getDataManager()->getDataDefinition(Util::TypeOf<AgentNode>(), name));
        if (!n || (!containsNode(n) && !addNode(n))) {
            error += "Missing/invalid AgentNode: " + name;
            return false;
        }
    }
    for (auto *n : getNodes())
        if (!dynamic_cast<AgentNode *>(n) || !static_cast<AgentNode *>(n)->resolve(error))
            return false;
    for (const auto &name : channelNames) {
        auto *c = dynamic_cast<AgentChannel *>(
            _parentModel->getDataManager()->getDataDefinition(Util::TypeOf<AgentChannel>(), name));
        if (!c || !c->resolve(error) || (!containsEdge(c) && !addEdge(c))) {
            error += "Missing/invalid AgentChannel: " + name;
            return false;
        }
    }
    return _check(error);
}
bool AgentNetwork::_check(std::string &error) {
    bool ok = DirectedGraphNetwork::_check(error);
    if (!environment || environment->getParentModel() != _parentModel) {
        error += "Missing/foreign environment";
        return false;
    }
    ok &= ModelDataDefinition::Check(environment, error);
    std::set<std::string> keys;
    std::set<std::pair<GraphNode *, GraphNode *>> links;
    if (getNodes().empty()) {
        error += "Empty agent population";
        ok = false;
    }
    for (auto *node : getNodes()) {
        auto *agent = dynamic_cast<AgentNode *>(node);
        if (!agent || !agent->resolve(error) || !keys.insert(agent->agentKey).second) {
            error += "Invalid/duplicate agent";
            ok = false;
        }
        if (node->getLevel() != getId()) {
            error += "Agent belongs to another network";
            ok = false;
        }
    }
    for (auto *edge : getEdges()) {
        auto *channel = dynamic_cast<AgentChannel *>(edge);
        if (!channel || !channel->resolve(error) ||
            !links.emplace(edge->getSource(), edge->getDestination()).second) {
            error += "Invalid/parallel channel";
            ok = false;
        }
    }
    if (getNumInputPorts() != 1 || getInputPortName(0) != "tick" || getNumOutputPorts() != 1 ||
        getOutputPortName(0) != "completed") {
        error += "Invalid agent port schema";
        ok = false;
    }
    if (!limits.payloadBytes || !limits.messagesPerRound || !limits.pendingBytes ||
        !limits.worldBytes) {
        error += "Invalid agent limits";
        ok = false;
    }
    return ok;
}
std::string AgentNetwork::signature() const {
    std::ostringstream s;
    auto part = [&](const std::string &v) { s << v.size() << ':' << v; };
    auto schema = [&](const agents::Schema &v) {
        for (auto &[k, p] : v) {
            part(k);
            s << p.initial.index() << int(p.policy);
            part(agents::encode(p.initial));
            part(p.minimum ? std::to_string(*p.minimum) : "");
            part(p.maximum ? std::to_string(*p.maximum) : "");
        }
    };
    for (auto *n : getNodes()) {
        auto *a = static_cast<AgentNode *>(n);
        part(a->agentKey);
        part(a->getBehavior()->getName());
        schema(a->getWorldModel()->properties);
    }
    for (auto &[a, b] : routes()) {
        part(a);
        part(b);
    }
    schema(environment->properties);
    s << limits.payloadBytes << ':' << limits.messagesPerRound << ':' << limits.pendingBytes << ':'
      << limits.worldBytes;
    return s.str();
}
void AgentNetwork::_initBetweenReplications() {
    DirectedGraphNetwork::_initBetweenReplications();
    runtime.reset();
    lastError = {};
    healthy = true;
    *lifecycle = "READY";
    try {
        std::string error;
        if (!resolveReferences(error))
            throw std::invalid_argument(error);
        std::vector<AgentNode *> nodes;
        for (auto *n : getNodes())
            nodes.push_back(static_cast<AgentNode *>(n));
        runtime = std::make_unique<agents::Runtime>(nodes, *environment, routes(), limits, ++epoch);
        frozen = signature();
    } catch (const std::exception &e) {
        fail({"INITIALIZATION", "", e.what()});
    }
}
const agents::State &AgentNetwork::state() const {
    if (!runtime)
        throw std::logic_error("AgentNetwork not initialized");
    return runtime->state();
}
std::string AgentNetwork::status() const {
    return *lifecycle;
}
void AgentNetwork::fail(const agents::Error &error) {
    lastError = error;
    healthy = false;
    *lifecycle = "FAILED";
    if (runtime) {
        runtime->valid = false;
        runtime->lastError = error;
    }
    traceError("ABM FAILED network=" + getName() + " epoch=" + std::to_string(epoch) +
               " agent=" + error.agent + " code=" + error.code + " detail=" + error.detail);
    _parentModel->getSimulation()->stop();
}
NetworkActivationResult AgentNetwork::_activate(const NetworkActivationFrame &frame) {
    NetworkActivationResult out(getNumOutputPorts());
    if (!frame.isPresent(0))
        return out;
    try {
        if (!runtime)
            _initBetweenReplications();
        if (!valid() || !runtime)
            return out;
        *lifecycle = "RUNNING";
        std::string error;
        if (!_check(error) || frozen != signature()) {
            fail({"CONFIGURATION", "", error});
            return out;
        }
        runtime->record = record;
        auto result = runtime->step(_parentModel->getSimulation()->getSimulatedTime());
        if (!result) {
            fail(result.error());
            return out;
        }
        out.setPresent(0, static_cast<double>(runtime->state().round));
    } catch (const std::exception &e) {
        fail({"EXCEPTION", "", e.what()});
    }
    return out;
}
bool AgentNetwork::_loadInstance(PersistenceRecord *f) {
    agents::version(f);
    if (!DefaultNetwork::_loadInstance(f))
        return false;
    environmentName = f->loadField("environment", std::string(""));
    if (f->find("agents") == f->end() || f->find("channels") == f->end())
        return false;
    auto nodes = agents::unsignedField(f, "agents", 0),
         channels = agents::unsignedField(f, "channels", 0);
    if (nodes > 65536 || channels > 1048576)
        return false;
    for (unsigned i = 0; i < nodes; ++i)
        nodeNames.push_back(f->loadField("agent" + std::to_string(i), std::string("")));
    for (unsigned i = 0; i < channels; ++i)
        channelNames.push_back(f->loadField("channel" + std::to_string(i), std::string("")));
    if (std::set<std::string>(nodeNames.begin(), nodeNames.end()).size() != nodeNames.size() ||
        std::set<std::string>(channelNames.begin(), channelNames.end()).size() !=
            channelNames.size())
        return false;
    auto limit = [&](const char *key, size_t fallback) {
        return std::get<int64_t>(agents::decode(0, f->loadField(key, std::to_string(fallback))));
    };
    auto a = limit("payloadBytes", 4096), b = limit("messagesPerRound", 1024),
         c = limit("pendingBytes", 4194304), d = limit("worldBytes", 16384);
    if (a <= 0 || b <= 0 || c <= 0 || d <= 0)
        return false;
    limits = {size_t(a), size_t(b), size_t(c), size_t(d)};
    registerResponse();
    return true;
}
void AgentNetwork::_saveInstance(PersistenceRecord *f, bool d) {
    std::string e;
    if (!resolveReferences(e))
        throw std::invalid_argument(e);
    // GenSerializer permits unknown plugin types in ordinary partial saves.
    // An agent experiment must not silently lose a behavior or a referenced type.
    auto registered = [&](ModelDataDefinition *data) {
        if (!_parentModel->getParentSimulator()->getPluginManager()->find(data->getClassname()))
            throw std::invalid_argument("Unregistered agent factory: " + data->getClassname());
    };
    registered(this);
    registered(environment);
    for (auto *node : getNodes()) {
        auto *agent = static_cast<AgentNode *>(node);
        registered(agent);
        registered(agent->getBehavior());
        registered(agent->getWorldModel());
    }
    for (auto *channel : getEdges())
        registered(channel);
    DefaultNetwork::_saveInstance(f, d);
    f->saveField("agentVersion", 1u);
    f->saveField("environment", environment->getName());
    f->saveField("agents", unsigned(getNodes().size()));
    unsigned i = 0;
    for (auto *n : getNodes())
        f->saveField("agent" + std::to_string(i++), n->getName());
    f->saveField("channels", unsigned(getEdges().size()));
    i = 0;
    for (auto *c : getEdges())
        f->saveField("channel" + std::to_string(i++), c->getName());
    f->saveField("payloadBytes", std::to_string(limits.payloadBytes));
    f->saveField("messagesPerRound", std::to_string(limits.messagesPerRound));
    f->saveField("pendingBytes", std::to_string(limits.pendingBytes));
    f->saveField("worldBytes", std::to_string(limits.worldBytes));
}
