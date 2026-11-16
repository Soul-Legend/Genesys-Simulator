#pragma once
class Model;
class AgentNetwork;
// Builds Create -> ModalModel -> Dispose and a four-round deterministic network.
AgentNetwork *buildPublicConsultation(Model *model);
