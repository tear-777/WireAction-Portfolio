#pragma once
#include "TuningSettings.h"
#include "../TimeAttackRanks.h"

class WirePlaygroundScene;

class GameTuning
{
public:
    static void ApplyStartupDisplayMode();
    static TimeAttackRanks LoadTimeAttackRanks();
    explicit GameTuning(WirePlaygroundScene& scene);
    TimeAttackRanks ranks;
    TuningSettings values;
#ifdef _DEBUG
    TuningSettings::Snapshot comparison[2];
    bool comparisonReady[2]{};
#endif
};
