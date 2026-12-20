#pragma once
#include <array>
#include <filesystem>

struct RunResult;

class TimeAttackRecords
{
public:
    static constexpr int stageCount = 3;
    using Times = std::array<int, 3>; // Distinct hundredths, fastest first. Empty slots are zero.
    enum class Status { Ready, Recovered, Unreadable, NewerVersion, WriteFailed };

    static std::filesystem::path DefaultPath();
    void Load(const std::filesystem::path& file = DefaultPath());
    void Record(const RunResult& run);
    Times ForStage(int stage) const;
    Status GetStatus() const { return m_status; }

private:
    bool Save() const;
    std::array<Times, stageCount> m_times{};
    std::filesystem::path m_file;
    Status m_status = Status::Unreadable;
    bool m_validPrimary = false;
};
