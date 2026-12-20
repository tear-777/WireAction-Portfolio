#pragma once

struct RunResult;
class TimeAttackRecords;
struct TimeAttackRanks;

namespace TitleMenuView
{
    enum class Entry { FreeRun, Stage1, Stage2, Stage3,
#ifdef _DEBUG
        Training,
#endif
        Count };

    void DrawStart(bool gamepad, float landingSeconds);
    // Mouse navigation updates the same selection used by the stick and keyboard.
    bool DrawEntries(const TimeAttackRecords& records, const TimeAttackRanks& ranks,
                     int& selection, bool loadFailed, bool gamepad);
    bool DrawResult(const RunResult& run, const TimeAttackRecords& records, const TimeAttackRanks& ranks,
                    int& selection, bool loadFailed, bool gamepad);
}
