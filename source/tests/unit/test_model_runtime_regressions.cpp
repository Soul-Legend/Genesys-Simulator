// Regression tests for kernel defects found while running textual (.gen) models in
// batch mode. Each test loads a small model through ModelManager::loadModel, the same
// path used by genesys_shell, so the tests cover parsing, model check and simulation.
#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

#include "kernel/simulator/PluginManager.h"
#include "kernel/simulator/Simulator.h"
#include "kernel/simulator/TraceManager.h"
#include "kernel/simulator/model/Model.h"
#include "kernel/simulator/model/ModelComponentManager.h"
#include "kernel/simulator/model/ModelManager.h"

namespace {
namespace fs = std::filesystem;

// Writes a model file in a private temporary directory and removes it afterwards.
class TemporaryModelDir {
public:
    TemporaryModelDir() {
        static std::atomic<unsigned long> next{0};
        root = fs::temp_directory_path() /
            ("genesys_model_regression_" + std::to_string(::getpid()) + "_" + std::to_string(++next));
        fs::create_directories(root);
    }
    ~TemporaryModelDir() {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
    fs::path write(const std::string& name, const std::string& contents) const {
        const fs::path path = root / name;
        std::ofstream output(path);
        output << contents;
        if (!output.good()) throw std::runtime_error("cannot write model fixture " + path.string());
        return path;
    }
    fs::path root;
};

std::string modelHeader(const std::string& name, double replicationLength) {
    return "# Genesys Simulation Model\n"
           "0   Simulator  \"GenESyS - GENeric and Expansible SYstem Simulator\" versionNumber=260705\n"
           "0   ModelInfo  \"" + name + "\" version=\"1.0\"\n"
           "0   ModelSimulation \"\" traceLevel=2 replicationLength=" + std::to_string(replicationLength) +
           " numberOfReplications=1 showReportsAfterReplicaton=0\n\n";
}

struct ModelRegressionFixture : testing::Test {
    Simulator simulator;
    TemporaryModelDir dir;

    void SetUp() override {
        simulator.getPluginManager()->autoInsertPlugins();
    }

    Model* load(const std::string& fileName, const std::string& contents) {
        const fs::path path = dir.write(fileName, contents);
        return simulator.getModelManager()->loadModel(path.string());
    }
};

// Counts simulation traces above the configured global level.
int g_tracesAboveLevel = 0;
int g_tracesFromSpecificLevel = 0;
TraceManager::Level g_globalLevel = TraceManager::Level::L5_event;
void countTraceLevels(TraceSimulationEvent event) {
    if (static_cast<int>(event.getTracelevel()) > static_cast<int>(g_globalLevel)) {
        ++g_tracesAboveLevel;
        if (event.getText().find("Let tArr") != std::string::npos) ++g_tracesFromSpecificLevel;
    }
}

const char* const kAssignModelBody =
    "# Model Data Definitions\n"
    "1   EntityType \"Cliente\"\n"
    "4   Attribute  \"tArr\"\n\n"
    "# Model Components\n"
    "10  Create     \"Chegada\" entityType=\"Cliente\" timeBetweenCreations=\"10\" nextId=11\n"
    "11  Assign     \"Marca\" assignments=1 assignDest[0]=\"tArr\" assignExpr[0]=\"TNOW\" nextId=13\n"
    "13  Dispose    \"Saida\" nexts=0\n";
} // namespace

// Component traces used to pass showAnyway=true, so L8/L9 messages such as
// "Let tArr = ..." were printed at any global level (about 1 GB per run in large models).
TEST_F(ModelRegressionFixture, ComponentSimulationTracesHonorGlobalTraceLevel) {
    Model* model = load("trace_level.gen", modelHeader("TraceLevel", 100.0) + kAssignModelBody);
    ASSERT_NE(model, nullptr);
    g_globalLevel = TraceManager::Level::L5_event;
    g_tracesAboveLevel = 0;
    g_tracesFromSpecificLevel = 0;
    model->getTracer()->setTraceLevel(g_globalLevel);
    model->getTracer()->addTraceSimulationHandler(&countTraceLevels);

    model->getSimulation()->start();

    EXPECT_EQ(g_tracesAboveLevel, 0);
}

// An element-specific trace level must still override the global level for that element.
TEST_F(ModelRegressionFixture, ElementSpecificTraceLevelStillOverridesGlobalLevel) {
    Model* model = load("trace_specific.gen", modelHeader("TraceSpecific", 100.0) + kAssignModelBody);
    ASSERT_NE(model, nullptr);
    ModelComponent* assign = model->getComponentManager()->find("Marca");
    ASSERT_NE(assign, nullptr);
    assign->defineTraceLevelSpecific(TraceManager::Level::L9_mostDetailed, true);
    g_globalLevel = TraceManager::Level::L5_event;
    g_tracesAboveLevel = 0;
    g_tracesFromSpecificLevel = 0;
    model->getTracer()->setTraceLevel(g_globalLevel);
    model->getTracer()->addTraceSimulationHandler(&countTraceLevels);

    model->getSimulation()->start();

    EXPECT_GT(g_tracesFromSpecificLevel, 0);
}

namespace {
// Reads the values of a Record output file, skipping its "#..." metadata lines.
std::vector<double> readNumbers(const fs::path& path) {
    std::ifstream input(path);
    std::vector<double> values;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line.front() == '#') continue;
        values.push_back(std::stod(line));
    }
    return values;
}
} // namespace

// IDENT dereferenced the current event unconditionally. Model::check evaluates every
// expression before the simulation starts, when there is no current event, so a model
// using IDENT crashed with a segmentation fault at "sim start".
TEST_F(ModelRegressionFixture, IdentIsCheckedWithoutCurrentEventAndEvaluatesDuringSimulation) {
    const fs::path output = dir.root / "ident.txt";
    Model* model = load("ident.gen", modelHeader("Ident", 100.0) +
        "# Model Data Definitions\n"
        "1   EntityType \"Cliente\"\n"
        "4   Attribute  \"meuId\"\n\n"
        "# Model Components\n"
        "10  Create     \"Chegada\" entityType=\"Cliente\" timeBetweenCreations=\"10\" nextId=11\n"
        "11  Assign     \"PegaId\" assignments=1 assignDest[0]=\"meuId\" assignExpr[0]=\"IDENT\" nextId=12\n"
        "12  Record     \"RegId\" expression=\"meuId\" expressionName=\"Id\" fileName=\"" + output.string() + "\" nextId=13\n"
        "13  Dispose    \"Saida\" nexts=0\n");
    ASSERT_NE(model, nullptr);

    EXPECT_DOUBLE_EQ(model->parseExpression("IDENT"), 0.0);
    ASSERT_TRUE(model->check());
    model->getSimulation()->start();

    const std::vector<double> ids = readNumbers(output);
    ASSERT_GE(ids.size(), 5u);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        EXPECT_GT(ids[i], 0.0);
        if (i > 0) EXPECT_NE(ids[i], ids[i - 1]);
    }
}
