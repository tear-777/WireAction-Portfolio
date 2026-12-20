#include "TimeAttackRecords.h"
#include "RunProgress.h"
#include <fstream>
#include <locale>
#include <string>
#include <Windows.h>
#include <ShlObj.h>

namespace
{
    constexpr int version = 1;
    enum class ReadResult { Missing, Invalid, Newer, Loaded };
    using Table = std::array<TimeAttackRecords::Times, TimeAttackRecords::stageCount>;

    ReadResult ReadTable(const std::filesystem::path& path, Table& times)
    {
        std::error_code error;
        if (!std::filesystem::exists(path, error)) return error ? ReadResult::Invalid : ReadResult::Missing;
        const auto bytes = std::filesystem::file_size(path, error);
        if (error || bytes > 4096) return ReadResult::Invalid;
        std::ifstream in(path);
        in.imbue(std::locale::classic());
        std::string key;
        int fileVersion;
        if (!(in >> key >> fileVersion) || key != "WireActionTimes") return ReadResult::Invalid;
        if (fileVersion > version) return ReadResult::Newer;
        if (fileVersion != version) return ReadResult::Invalid;

        Table parsed{};
        int expectedStage = 1;
        for (auto& row : parsed) {
            int stage;
            if (!(in >> stage) || stage != expectedStage++) return ReadResult::Invalid;
            int previous = -1;
            for (int& time : row) {
                if (!(in >> time) || time < 0) return ReadResult::Invalid;
                if (time && (previous == 0 || time <= previous)) return ReadResult::Invalid;
                previous = time;
            }
        }
        if (!(in >> key) || key != "end" || !(in >> std::ws).eof() || in.bad()) return ReadResult::Invalid;
        times = parsed;
        return ReadResult::Loaded;
    }
}

std::filesystem::path TimeAttackRecords::DefaultPath()
{
    PWSTR root = nullptr;
    const auto result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &root);
    const std::filesystem::path folder(SUCCEEDED(result) ? root : L"");
    CoTaskMemFree(root);
    if (folder.empty()) return {};
    return folder / L"WireAction" / L"times.txt";
}

void TimeAttackRecords::Load(const std::filesystem::path& file)
{
    m_file = file;
    m_times = {};
    m_status = Status::Unreadable;
    m_validPrimary = false;
    if (file.empty()) return;
    const auto primary = ReadTable(file, m_times);
    if (primary == ReadResult::Loaded) {
        m_validPrimary = true;
        m_status = Status::Ready;
    } else if (primary == ReadResult::Newer) {
        m_status = Status::NewerVersion;
    } else {
        const auto backup = ReadTable(file.wstring() + L".bak", m_times);
        if (backup == ReadResult::Loaded) m_status = Status::Recovered;
        else if (backup == ReadResult::Newer) m_status = Status::NewerVersion;
        else if (primary == ReadResult::Missing && backup == ReadResult::Missing) m_status = Status::Ready;
    }
}

TimeAttackRecords::Times TimeAttackRecords::ForStage(int stage) const
{
    return stage >= 1 && stage <= stageCount ? m_times[stage - 1] : Times{};
}

void TimeAttackRecords::Record(const RunResult& run)
{
    if (run.mode != RunMode::TimeAttack || !run.cleared || run.stage < 1 || run.stage > stageCount) return;
    int time = RunCentiseconds(run.elapsedSeconds);
    if (!time) return;
    auto& row = m_times[run.stage - 1];
    const auto place = std::find_if(row.begin(), row.end(), [time](int slot) { return !slot || slot >= time; });
    if (place != row.end() && *place != time) {
        std::move_backward(place, row.end() - 1, row.end());
        *place = time;
    } else if (m_status != Status::WriteFailed && m_status != Status::Recovered) return;

    // Keep the current session playable even when a file cannot be safely replaced.
    if (m_status == Status::Unreadable || m_status == Status::NewerVersion) return;
    if (Save()) {
        m_validPrimary = true;
        m_status = Status::Ready;
    } else m_status = Status::WriteFailed;
}

bool TimeAttackRecords::Save() const
{
    std::error_code error;
    if (m_file.has_parent_path()) std::filesystem::create_directories(m_file.parent_path(), error);
    if (error) return false;
    const auto temp = m_file.wstring() + L".tmp";
    const auto backup = m_file.wstring() + L".bak";
    std::ofstream out{std::filesystem::path(temp), std::ios::trunc};
    out.imbue(std::locale::classic());
    out << "WireActionTimes " << version << '\n';
    int stage = 1;
    for (const auto& row : m_times) {
        out << stage++;
        for (int time : row) out << ' ' << time;
        out << '\n';
    }
    out << "end\n";
    out.close();
    if (!out) return false;
    // Never overwrite a recovered backup with the damaged primary.
    if (m_validPrimary && !CopyFileW(m_file.c_str(), backup.c_str(), FALSE)) return false;
    // A sync client can briefly hold the file just after it was copied.
    for (int attempt = 0; ; ++attempt) {
        if (MoveFileExW(temp.c_str(), m_file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        const DWORD errorCode = GetLastError();
        if (attempt == 2 || (errorCode != ERROR_ACCESS_DENIED && errorCode != ERROR_SHARING_VIOLATION))
            return false;
        Sleep(2);
    }
}
