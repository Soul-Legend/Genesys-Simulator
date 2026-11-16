#include "applications/modelSpecific/smarts/Agents/PublicConsultation.h"
#include "kernel/simulator/Event.h"
#include "kernel/simulator/Simulator.h"
#include "kernel/simulator/essentialPlugins/Entity.h"
#include "plugins/components/ModalModel/ModalModel.h"
#include "plugins/data/Agents/AgentNetwork.h"
#include "plugins/data/Agents/AgentPersistence.h"
#include "plugins/data/Agents/PublicConsultationBehavior.h"
#include <fstream>
#include <gtest/gtest.h>
#include <unistd.h>

using namespace agents;
namespace {
class Policy : public AgentBehavior {
  public:
    Policy(Model *m, std::function<Result<Decision>(const Observation &)> f)
        : AgentBehavior(m, "TestAgentPolicy", "Policy"), fn(std::move(f)) {}
    Result<Decision> decide(const Observation &o) const override {
        return fn(o);
    }
    std::function<Result<Decision>(const Observation &)> fn;
};
class AgentsTest : public testing::Test {
  protected:
    Simulator sim;
    Model *model = sim.getModelManager()->newModel();
    AgentNetwork *network = nullptr;
    AgentNode *a = nullptr;
    AgentNode *b = nullptr;
    Policy *policy = nullptr;
    void setup(std::function<Result<Decision>(const Observation &)> f) {
        network = new AgentNetwork(model, "N");
        auto *env = new AgentEnvironment(model, "Env");
        env->properties = {{"count", {int64_t(0), UpdatePolicy::SumInt64}},
                           {"flag", {false}},
                           {"readonly", {int64_t(0), UpdatePolicy::ReadOnly}}};
        network->setEnvironment(env);
        auto *world = new AgentWorldModel(model, "World");
        world->properties = {{"n", {int64_t(0)}}};
        policy = new Policy(model, std::move(f));
        a = new AgentNode(model, "A");
        b = new AgentNode(model, "B");
        for (auto *n : {a, b}) {
            n->setBehavior(policy);
            n->setWorldModel(world);
            ASSERT_TRUE(network->addNode(n));
        }
        auto *channel = new AgentChannel(model, "AB");
        channel->setSource(a);
        channel->setDestination(b);
        ASSERT_TRUE(network->addEdge(channel));
    }
    NetworkActivationResult tick() {
        NetworkActivationFrame f(1);
        f.setPresent(0, 0);
        return network->activate(f);
    }
    std::unique_ptr<Runtime> runtime() {
        return std::make_unique<Runtime>(std::vector<AgentNode *>{a, b}, *network->getEnvironment(),
                                         Routes{{"A", "B"}}, Limits{}, 1);
    }
};
class ModalProbe : public ModalModel {
  public:
    ModalProbe(Model *m) : ModalModel(m, "Modal") {}
    void dispatch(Entity *e) {
        _onDispatchEvent(e, 0);
    }
};
std::string temp(const std::string &suffix) {
    return "/tmp/genesys_agents_" + std::to_string(getpid()) + suffix;
}
std::string read(const std::string &path) {
    std::ifstream f(path);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
} // namespace

TEST_F(AgentsTest, PrivateWorldsAreIndependentAndReset) {
    setup([](const Observation &o) -> Result<Decision> {
        Decision d;
        if (o.agentKey == "A")
            d.updates["n"] = int64_t(7);
        return d;
    });
    ASSERT_EQ(a->getWorldModel(), b->getWorldModel());
    ASSERT_EQ(tick().countPresent(), 1u);
    EXPECT_EQ(std::get<int64_t>(network->state().worlds.at("A").at("n")), 7);
    EXPECT_EQ(std::get<int64_t>(network->state().worlds.at("B").at("n")), 0);
    auto epoch = network->getEpoch();
    ModelDataDefinition::InitBetweenReplications(network);
    EXPECT_GT(network->getEpoch(), epoch);
    EXPECT_EQ(network->state().round, 0u);
    EXPECT_TRUE(network->state().pending.empty());
    EXPECT_EQ(std::get<int64_t>(network->state().worlds.at("A").at("n")), 0);
}
TEST_F(AgentsTest, SnapshotAndMessagesDoNotDependOnEvaluationOrder) {
    setup([](const Observation &o) -> Result<Decision> {
        Decision d;
        d.updates["n"] = std::get<int64_t>(o.environment.at("count"));
        d.environment.push_back({"count", int64_t(1), UpdatePolicy::SumInt64});
        if (o.agentKey == "A" && o.round == 1)
            d.sends.push_back({"B", "olá"});
        if (o.agentKey == "B" && !o.inbox.empty())
            d.updates["n"] = int64_t(99);
        return d;
    });
    auto forward = runtime(), reverse = runtime();
    for (unsigned i = 0; i < 4; ++i) {
        ASSERT_TRUE(forward->step(0));
        ASSERT_TRUE(reverse->step(0, true));
        EXPECT_EQ(forward->state(), reverse->state());
        if (i == 0)
            EXPECT_EQ(std::get<int64_t>(forward->state().worlds.at("B").at("n")), 0);
        if (i == 1)
            EXPECT_EQ(std::get<int64_t>(forward->state().worlds.at("B").at("n")), 99);
    }
}
TEST_F(AgentsTest, SameTimestampProducesTwoRoundsAndNoOpStillCompletes) {
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    EXPECT_EQ(tick().getValue(0), 1);
    EXPECT_EQ(tick().getValue(0), 2);
    EXPECT_TRUE(network->valid());
    EXPECT_EQ(network->state().round, 2u);
}
TEST_F(AgentsTest, AbsentTickDoesNotRunRound) {
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    EXPECT_EQ(network->activate(NetworkActivationFrame(1)).countPresent(), 0u);
    EXPECT_EQ(tick().getValue(0), 1);
}
TEST_F(AgentsTest, ExclusiveConflictRollsBackEveryAgentAndMessage) {
    setup([](const Observation &o) -> Result<Decision> {
        Decision d;
        d.updates["n"] = int64_t(5);
        d.environment.push_back({"flag", true, UpdatePolicy::ReplaceExclusive});
        if (o.agentKey == "A")
            d.sends.push_back({"B", "x"});
        return d;
    });
    auto r = runtime();
    auto before = r->state();
    EXPECT_FALSE(r->step(0));
    EXPECT_EQ(r->lastError.code, "ENV_CONFLICT");
    EXPECT_EQ(r->state(), before);
    EXPECT_FALSE(r->step(0));
    EXPECT_EQ(r->attempts, 1u);
}
TEST_F(AgentsTest, LastAgentExceptionPreservesInboxAndPreparedWorld) {
    setup([](const Observation &o) -> Result<Decision> {
        Decision d;
        if (o.round == 1 && o.agentKey == "A")
            d.sends.push_back({"B", "x"});
        if (o.round == 2 && o.agentKey == "B")
            throw std::bad_alloc();
        d.updates["n"] = int64_t(o.round);
        return d;
    });
    auto r = runtime();
    ASSERT_TRUE(r->step(0));
    auto before = r->state();
    EXPECT_FALSE(r->step(1));
    EXPECT_EQ(r->state(), before);
    EXPECT_EQ(r->lastError.agent, "B");
}
TEST_F(AgentsTest, ExplicitBehaviorErrorInvalidatesRound) {
    setup([](const Observation &) -> Result<Decision> {
        return std::unexpected(Error{"REJECT", "", "test"});
    });
    EXPECT_EQ(tick().countPresent(), 0u);
    EXPECT_FALSE(network->valid());
    EXPECT_EQ(network->error().code, "REJECT");
}
TEST_F(AgentsTest, InvalidRouteRejectsAllSends) {
    setup([](const Observation &o) -> Result<Decision> {
        Decision d;
        d.sends.push_back({o.agentKey == "A" ? "B" : "A", "x"});
        return d;
    });
    auto r = runtime();
    EXPECT_FALSE(r->step(0));
    EXPECT_EQ(r->lastError.code, "ROUTE");
    EXPECT_TRUE(r->state().pending.empty());
}
TEST(AgentMessages, LimitsEncodingAndMissingRecipient) {
    std::map<std::string, Decision> d{{"A", {}}, {"B", {}}};
    Routes routes{{"A", "B"}};
    Limits limits;
    d["A"].sends = {{"B", ""}};
    EXPECT_FALSE(MessageBroker::prepare(1, d, routes, limits));
    d["A"].sends = {{"B", std::string("\xc0\x80", 2)}};
    EXPECT_FALSE(MessageBroker::prepare(1, d, routes, limits));
    d["A"].sends = {{"B", "olá"}};
    EXPECT_TRUE(MessageBroker::prepare(1, d, routes, limits));
    limits.payloadBytes = 1;
    EXPECT_FALSE(MessageBroker::prepare(1, d, routes, limits));
    limits.payloadBytes = 100;
    limits.pendingBytes = 1;
    EXPECT_FALSE(MessageBroker::prepare(1, d, routes, limits));
    limits.pendingBytes = 100;
    limits.messagesPerRound = 1;
    d["A"].sends.push_back({"B", "two"});
    EXPECT_FALSE(MessageBroker::prepare(1, d, routes, limits));
    d["A"].sends = {{"X", "x"}};
    EXPECT_FALSE(MessageBroker::prepare(1, d, routes, limits));
}
TEST_F(AgentsTest, InvalidWorldTypeOrUnknownPropertyIsAtomic) {
    setup([](const Observation &) -> Result<Decision> {
        Decision d;
        d.updates["n"] = true;
        return d;
    });
    auto r = runtime();
    auto before = r->state();
    EXPECT_FALSE(r->step(0));
    EXPECT_EQ(r->state(), before);
    policy->fn = [](const Observation &) -> Result<Decision> {
        Decision d;
        d.updates["missing"] = int64_t(1);
        return d;
    };
    r = runtime();
    EXPECT_FALSE(r->step(0));
}
TEST_F(AgentsTest, EnvironmentOverflowPolicyBoundsAndDisjointWrites) {
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    auto *env = network->getEnvironment();
    auto old = initialValues(env->properties);
    std::map<std::string, Decision> d{{"A", {}}, {"B", {}}};
    d["A"].environment = {{"count", std::numeric_limits<int64_t>::max(), UpdatePolicy::SumInt64}};
    d["B"].environment = {{"count", int64_t(1), UpdatePolicy::SumInt64}};
    EXPECT_FALSE(env->resolve(old, d));
    d["A"].environment = {{"readonly", int64_t(1), UpdatePolicy::ReplaceExclusive}};
    d["B"] = {};
    EXPECT_FALSE(env->resolve(old, d));
    d["A"].environment = {{"count", int64_t(1), UpdatePolicy::ReplaceExclusive}};
    EXPECT_FALSE(env->resolve(old, d));
    d["A"].environment = {{"flag", true, UpdatePolicy::ReplaceExclusive}};
    d["B"].environment = {{"count", int64_t(1), UpdatePolicy::SumInt64}};
    EXPECT_TRUE(env->resolve(old, d));
    env->properties.at("count").maximum = 0;
    EXPECT_FALSE(env->resolve(old, d));
}
TEST_F(AgentsTest, ObserverFailureOccursAfterPublicationAndCannotRetry) {
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    network->record = [](const State &) { throw std::runtime_error("disk full"); };
    EXPECT_EQ(tick().countPresent(), 0u);
    EXPECT_EQ(network->state().round, 1u);
    EXPECT_FALSE(network->valid());
    EXPECT_EQ(tick().countPresent(), 0u);
    EXPECT_EQ(network->state().round, 1u);
}
TEST_F(AgentsTest, ConfigurationAndTopologyCannotChangeDuringExecution) {
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    ASSERT_EQ(tick().countPresent(), 1u);
    EXPECT_FALSE(network->removeNode(a));
    EXPECT_THROW(network->setEnvironment(network->getEnvironment()), std::logic_error);
    a->getWorldModel()->properties.at("n").initial = int64_t(5);
    EXPECT_EQ(tick().countPresent(), 0u);
    EXPECT_EQ(network->state().round, 1u);
}
TEST_F(AgentsTest, NestedActivationInvalidatesOuterRound) {
    setup([this](const Observation &o) -> Result<Decision> {
        if (o.agentKey == "A")
            tick();
        return Decision{};
    });
    EXPECT_EQ(tick().countPresent(), 0u);
    EXPECT_FALSE(network->valid());
    EXPECT_EQ(network->state().round, 0u);
}
TEST_F(AgentsTest, ModalPreservesTokenOnSuccessAndConsumesItOnFailure) {
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    ModalProbe modal(model);
    modal.setNetwork(network);
    modal.setInputBinding(0, "0");
    modal.setOutputBinding(0, "AgentRound");
    // Routing to itself lets us inspect the queued event without executing it.
    modal.getConnectionManager()->insert(&modal);
    auto *token = model->createEntity("Token", true);
    modal.dispatch(token);
    ASSERT_EQ(model->getFutureEvents()->size(), 1u);
    auto *event = model->getFutureEvents()->front();
    EXPECT_EQ(event->getEntity(), token);
    EXPECT_EQ(token->getAttributeValue("AgentRound"), 1);
    model->getFutureEvents()->pop_front();
    delete event;
    policy->fn = [](const Observation &) -> Result<Decision> {
        throw std::runtime_error("bad policy");
    };
    modal.dispatch(token);
    EXPECT_TRUE(model->getFutureEvents()->empty());
    EXPECT_EQ(model->getDataManager()->getDataDefinition(Util::TypeOf<Entity>(), "Token"), nullptr);
}
TEST(AgentConsultation, FourRoundOracleAndTwoReplications) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    auto *n = buildPublicConsultation(model);
    std::vector<State> records;
    n->record = [&](const State &s) { records.push_back(s); };
    model->getSimulation()->setNumberOfReplications(2);
    model->getSimulation()->start();
    ASSERT_TRUE(n->valid()) << n->error().detail;
    ASSERT_EQ(records.size(), 8u);
    for (size_t i = 0; i < 4; ++i)
        EXPECT_EQ(records[i], records[i + 4]);
    EXPECT_EQ(records[0].pending.size(), 2u);
    EXPECT_EQ(std::get<int64_t>(records[0].environment.at("votes")), 0);
    EXPECT_EQ(std::get<int64_t>(records[1].environment.at("votes")), 2);
    EXPECT_EQ(records[1].pending.size(), 2u);
    EXPECT_EQ(std::get<std::string>(records[2].environment.at("result")), "tie");
    EXPECT_TRUE(records[2].pending.empty());
    EXPECT_EQ(records[2].worlds, records[3].worlds);
    EXPECT_EQ(records[2].environment, records[3].environment);
    EXPECT_EQ(std::get<int64_t>(records[2].worlds.at("O").at("responses")), 2);
    model->getSimulation()->start();
    EXPECT_EQ(records.size(), 16u);
}
TEST(AgentPersistence, RoundTripConcreteTypesAndOnlyConfiguration) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    auto *network = buildPublicConsultation(model);
    auto path = temp(".gen");
    ASSERT_TRUE(model->save(path));
    auto contents = read(path);
    EXPECT_EQ(contents.find("sentRound"), std::string::npos);
    auto *loaded = sim.getModelManager()->newModel();
    ASSERT_TRUE(loaded->load(path));
    auto *n = dynamic_cast<AgentNetwork *>(
        loaded->getDataManager()->getDataDefinition("AgentNetwork", "Consultation"));
    ASSERT_NE(n, nullptr);
    ASSERT_EQ(n->getNodes().size(), 3u);
    EXPECT_EQ(n->getEdges().size(), 4u);
    EXPECT_EQ(loaded->getDataManager()->getDataDefinitionList("AgentNode")->size(), 3u);
    EXPECT_EQ(loaded->getDataManager()->getDataDefinitionList("AgentChannel")->size(), 4u);
    for (auto *node : n->getNodes())
        EXPECT_EQ(node->getClassname(), "AgentNode");
    loaded->getSimulation()->start();
    ASSERT_TRUE(n->valid());
    EXPECT_EQ(n->state().round, 4u);
    ASSERT_TRUE(loaded->save(path));
    auto *again = sim.getModelManager()->newModel();
    ASSERT_TRUE(again->load(path));
    auto *fresh = dynamic_cast<AgentNetwork *>(
        again->getDataManager()->getDataDefinition("AgentNetwork", "Consultation"));
    again->getSimulation()->start();
    EXPECT_EQ(fresh->state(), n->state());
    unlink(path.c_str());
}
TEST(AgentPersistence, MalformedReferencesAndVersionPreserveOpenModel) {
    Simulator sim;
    auto *source = sim.getModelManager()->newModel();
    buildPublicConsultation(source);
    auto path = temp("_invalid.gen");
    ASSERT_TRUE(source->save(path));
    auto original = read(path);
    auto *target = sim.getModelManager()->newModel();
    auto *sentinel = new AgentWorldModel(target, "Keep");
    auto broken = original;
    auto pos = broken.find("Consultation.Environment");
    ASSERT_NE(pos, std::string::npos);
    broken.replace(pos, 23, "Missing.Environment");
    {
        std::ofstream f(path);
        f << broken;
    }
    EXPECT_FALSE(target->load(path));
    EXPECT_EQ(target->getDataManager()->getDataDefinition("AgentWorldModel", "Keep"), sentinel);
    broken = original;
    pos = broken.find("agentVersion=1");
    if (pos == std::string::npos)
        pos = broken.find("agentVersion = 1");
    ASSERT_NE(pos, std::string::npos);
    auto one = broken.find('1', pos);
    broken[one] = '9';
    {
        std::ofstream f(path);
        f << broken;
    }
    EXPECT_FALSE(target->load(path));
    unlink(path.c_str());
}
TEST(AgentPersistence, SemanticSaveFailurePreservesDestination) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    auto *n = buildPublicConsultation(model);
    auto path = temp("_save.gen");
    ASSERT_TRUE(model->save(path));
    auto before = read(path);
    n->getEnvironment()->properties.at("votes").initial = true;
    EXPECT_FALSE(model->save(path));
    EXPECT_EQ(read(path), before);
    unlink(path.c_str());
}
TEST(AgentSchema, ScalarRoundTripAndInvalidInitialValues) {
    for (Value value : {Value(int64_t(-9223372036854775807LL)), Value(1.2345678901234567),
                        Value(true), Value(std::string("á \"x\""))})
        EXPECT_EQ(decode(value.index(), encode(value)), value);
    EXPECT_THROW(decode(0, "1trailing"), std::invalid_argument);
    EXPECT_THROW(decode(1, "nan"), std::invalid_argument);
    EXPECT_THROW(decode(2, "yes"), std::invalid_argument);
    Schema s{{"x", {int64_t(1), UpdatePolicy::ReplaceExclusive, 2, 3}}};
    EXPECT_FALSE(validate(s, initialValues(s)));
}

TEST_F(AgentsTest, InvalidInitializationAndSharedNodeAreRejected) {
    auto *empty = new AgentNetwork(model, "Empty");
    NetworkActivationFrame f(1);
    f.setPresent(0, 1);
    EXPECT_EQ(empty->activate(f).countPresent(), 0u);
    EXPECT_FALSE(empty->valid());
    setup([](const Observation &) -> Result<Decision> { return Decision{}; });
    auto *other = new AgentNetwork(model, "Other");
    EXPECT_FALSE(other->addNode(a));
    EXPECT_EQ(a->getLevel(), network->getId());
}
TEST(AgentConsultation, FatalFailureStopsBeforeNextRound) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    auto *n = buildPublicConsultation(model);
    auto *failing = new Policy(model, [](const Observation &o) -> Result<Decision> {
        if (o.round == 2)
            throw std::runtime_error("failure");
        return Decision{};
    });
    static_cast<AgentNode *>(n->getNodes().front())->setBehavior(failing);
    model->getSimulation()->start();
    EXPECT_FALSE(n->valid());
    EXPECT_EQ(n->status(), "FAILED");
    EXPECT_EQ(n->state().round, 1u);
    bool invalidResponse = false;
    for (auto *response : *model->getResponses()->list())
        if (response->getName() == "ABM.valid")
            invalidResponse = response->getValue() == "0.000000";
    EXPECT_TRUE(invalidResponse);
}
TEST(AgentConsultation, UserStopIsDistinctFromFailure) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    auto *n = buildPublicConsultation(model);
    n->record = [&](const State &s) {
        if (s.round == 2)
            model->getSimulation()->stop();
    };
    model->getSimulation()->start();
    EXPECT_TRUE(n->valid());
    EXPECT_EQ(n->status(), "INTERRUPTED");
    EXPECT_EQ(n->state().round, 2u);
}
TEST(AgentPlugins, StrictFactoriesAndMetadataCompletionAreSafe) {
    Simulator sim;
    registerPublicConsultationPlugins(sim);
    std::unique_ptr<List<Plugin *>> plugins(
        sim.getPluginManager()->completePluginsFieldsAndTemplates());
    auto *model = sim.getModelManager()->newModel();
    PersistenceRecord fields(*model->getPersistence());
    EXPECT_EQ(AgentNetwork::LoadInstance(model, &fields), nullptr);
    for (const auto &type :
         {"AgentNode", "AgentChannel", "AgentNetwork", "AgentWorldModel", "AgentEnvironment",
          "NoOpAgentBehavior", "PublicConsultationBehavior"}) {
        ASSERT_NE(sim.getPluginManager()->find(type), nullptr) << type;
    }
}

TEST(AgentPlugins, DiscoveryDoesNotPolluteUnrelatedModelDiagnostics) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    registerPublicConsultationPlugins(sim);
    std::unique_ptr<List<Plugin *>> plugins(
        sim.getPluginManager()->completePluginsFieldsAndTemplates());
    std::string diagnostics;
    for (const auto &error : *model->getTracer()->errorMessages()->list())
        diagnostics += error + "\n";
    EXPECT_TRUE(model->getTracer()->errorMessages()->empty()) << diagnostics;
}

TEST(AgentPersistence, IncompleteAgentRecordsAreRejected) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    PersistenceRecord fields(*model->getPersistence());
    fields.saveField("agentVersion", 1u);
    EXPECT_EQ(AgentWorldModel::LoadInstance(model, &fields), nullptr);
    fields.saveField("propertyCount", 1u);
    fields.saveField("property0.key", std::string("x"));
    EXPECT_EQ(AgentWorldModel::LoadInstance(model, &fields), nullptr);
    fields.saveField("agentVersion", std::string("1trailing"));
    EXPECT_EQ(NoOpAgentBehavior::LoadInstance(model, &fields), nullptr);
}

TEST(AgentPersistence, UnregisteredBehaviorCannotProducePartialSuccessfulSave) {
    Simulator sim;
    auto *model = sim.getModelManager()->newModel();
    auto *n = buildPublicConsultation(model);
    auto path = temp("_unregistered.gen");
    ASSERT_TRUE(model->save(path));
    auto previous = read(path);
    auto *behavior =
        new Policy(model, [](const Observation &) -> Result<Decision> { return Decision{}; });
    static_cast<AgentNode *>(n->getNodes().front())->setBehavior(behavior);
    EXPECT_FALSE(model->save(path));
    EXPECT_EQ(read(path), previous);
    unlink(path.c_str());
}
