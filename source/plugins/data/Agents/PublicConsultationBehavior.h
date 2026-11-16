#pragma once
#include "AgentBehavior.h"

// Deterministic demonstration policy. Role and vote are private world values.
class PublicConsultationBehavior : public AgentBehavior {
  public:
    PublicConsultationBehavior(Model *m, std::string n = "")
        : AgentBehavior(m, Util::TypeOf<PublicConsultationBehavior>(), n) {}
    agents::Result<agents::Decision> decide(const agents::Observation &) const override;
    static PluginInformation *GetPluginInformation();
    static ModelDataDefinition *NewInstance(Model *, std::string);
    static ModelDataDefinition *LoadInstance(Model *, PersistenceRecord *);

  protected:
    bool _loadInstance(PersistenceRecord *) override;
    void _saveInstance(PersistenceRecord *, bool) override;
};
