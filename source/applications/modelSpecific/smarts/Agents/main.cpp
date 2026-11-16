#include "PublicConsultation.h"
#include "kernel/simulator/Simulator.h"
#include "plugins/data/Agents/AgentNetwork.h"
#include "plugins/data/Agents/AgentPersistence.h"
#include <fstream>
#include <iomanip>
#include <iostream>

namespace {
void text(std::ostream &out, const std::string &s) {
    out << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\')
            out << '\\' << char(c);
        else if (c < 32)
            out << "\\u00" << "0123456789abcdef"[c >> 4] << "0123456789abcdef"[c & 15];
        else
            out << char(c);
    }
    out << '"';
}
void values(std::ostream &out, const agents::Values &values) {
    out << '{';
    bool first = true;
    for (auto &[key, value] : values) {
        if (!first)
            out << ',';
        first = false;
        text(out, key);
        out << ':';
        if (auto *s = std::get_if<std::string>(&value))
            text(out, *s);
        else if (auto *b = std::get_if<bool>(&value))
            out << (*b ? "true" : "false");
        else
            out << agents::encode(value);
    }
    out << '}';
}
void state(std::ostream &out, const agents::State &s) {
    out << "{\"round\":" << s.round << ",\"environment\":";
    values(out, s.environment);
    out << ",\"worlds\":{";
    bool first = true;
    for (auto &[key, world] : s.worlds) {
        if (!first)
            out << ',';
        first = false;
        text(out, key);
        out << ':';
        values(out, world);
    }
    out << "},\"messages\":[";
    first = true;
    for (auto &m : s.pending) {
        if (!first)
            out << ',';
        first = false;
        out << "{\"sender\":";
        text(out, m.sender);
        out << ",\"recipient\":";
        text(out, m.recipient);
        out << ",\"payload\":";
        text(out, m.payload);
        out << ",\"sentRound\":" << m.sentRound << ",\"availableRound\":" << m.availableRound
            << ",\"sequence\":" << m.sequence << '}';
    }
    out << "]}";
}
} // namespace
int main(int argc, char **argv) {
    Simulator simulator;
    auto *model = simulator.getModelManager()->newModel();
    auto *network = buildPublicConsultation(model);
    if (argc >= 2 && !model->save(argv[1]))
        return 2;
    std::ofstream log;
    if (argc >= 3) {
        log.open(argv[2]);
        if (!log)
            return 3;
    }
    std::optional<agents::State> before;
    network->record = [&](const agents::State &s) {
        std::cout << "round=" << s.round
                  << " votes=" << std::get<int64_t>(s.environment.at("votes"))
                  << " pending=" << s.pending.size() << '\n';
        if (log.is_open()) {
            log << "{\"schemaVersion\":1,\"epoch\":" << network->getEpoch()
                << ",\"time\":" << model->getSimulation()->getSimulatedTime() << ",\"before\":";
            if (before)
                state(log, *before);
            else {
                agents::State initial;
                initial.environment = agents::initialValues(network->getEnvironment()->properties);
                for (auto *n : network->getNodes()) {
                    auto *a = static_cast<AgentNode *>(n);
                    initial.worlds[a->agentKey] =
                        agents::initialValues(a->getWorldModel()->properties);
                }
                state(log, initial);
            }
            log << ",\"after\":";
            state(log, s);
            log << "}\n";
            log.flush();
            if (!log)
                throw std::runtime_error("Cannot write round record");
        }
        before = s;
    };
    model->getSimulation()->start();
    if (log.is_open()) {
        log << "{\"status\":\"" << network->status()
            << "\",\"valid\":" << (network->valid() ? "true" : "false") << "}\n";
        log.flush();
        if (!log)
            return 3;
    }
    return network->valid() && network->status() == "COMPLETE" && network->state().round == 4 &&
                   std::get<std::string>(network->state().environment.at("result")) == "tie"
               ? 0
               : 1;
}
