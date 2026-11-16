#pragma once
class Model;
class AgentNetwork;
class Simulator;
// Register only the plugins used by this example, without optional R/AI providers.
void registerPublicConsultationPlugins(Simulator &simulator);
// Builds Create -> ModalModel -> Dispose and a four-round deterministic network.
AgentNetwork *buildPublicConsultation(Model *model);
