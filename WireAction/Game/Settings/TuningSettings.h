#pragma once
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <map>
#include <vector>
#include <string>
#include <cmath>
#include <iomanip>
#include <locale>
#include <Windows.h>

// Explicit bindings contain tuning parameters only, never live simulation state.
class TuningSettings
{
    struct Entry
    {
        std::string key;
        float* number;
        bool* toggle;
        float minimum, maximum, initial;
        float Read() const { return number ? *number : (*toggle ? 1.f : 0.f); }
        void Write(float value) const { if(number) *number=value; else *toggle=value!=0; }
    };
    std::vector<Entry> entries;
public:
    using Snapshot = std::map<std::string, float>;
    Snapshot Capture() const
    {
        Snapshot result;
        for (const auto& e : entries) result.emplace(e.key, e.Read());
        return result;
    }
    bool Apply(const Snapshot& values)
    {
        if (values.size() != entries.size()) return false;
        for (const auto& e : entries)
        {
            const auto it = values.find(e.key);
            if (it == values.end() || !std::isfinite(it->second) ||
                it->second < e.minimum || it->second > e.maximum ||
                (e.toggle && it->second != 0 && it->second != 1)) return false;
        }
        for (const auto& e : entries) e.Write(values.at(e.key));
        status = "比較用の値を適用しました。ファイルには保存していません。";
        return true;
    }
    std::filesystem::path path;
    std::string status;
    void Add(const char* key,float& value,float minimum,float maximum)
    { entries.push_back({key,&value,nullptr,(std::min)(minimum,value),(std::max)(maximum,value),value}); }
    void Add(const char* key,bool& value)
    { Add(key,value,value); }
    void Add(const char* key,bool& value,bool initial)
    { entries.push_back({key,nullptr,&value,0,1,initial ? 1.f : 0.f}); }
    void Defaults()
    {
        for(const auto& e:entries) e.Write(e.initial);
        status="標準値に戻しました。次回も使うには保存してください。";
    }
    bool Load()
    {
        std::ifstream file(path);
        if(!file) { status="保存設定なし、または読込不可。現在の値を使用します。"; return false; }
        file.imbue(std::locale::classic());
        std::map<std::string,float> values;
        std::string line;
        bool version=false;
        while(std::getline(file,line))
        {
            if(line.empty() || line[0]=='#') continue;
            const auto split=line.find('=');
            if(split==std::string::npos) { status="設定の形式が不正です。変更していません。"; return false; }
            const auto key=line.substr(0,split);
            std::istringstream input(line.substr(split+1));
            input.imbue(std::locale::classic());
            float value;
            if(!(input>>value) || !std::isfinite(value) || !(input>>std::ws).eof() || values.count(key))
            { status="設定値が不正です。変更していません。"; return false; }
            if(key=="version") version=value==1;
            values[key]=value;
        }
        if(file.bad() || !version) { status="設定を読み込めません。形式のバージョンを確認してください。"; return false; }
        // Validate the complete file before applying any changes.
        for(const auto& e:entries)
        {
            const auto it=values.find(e.key);
            if(it==values.end()) continue;
            const auto value=it->second;
            if(value<e.minimum || value>e.maximum || (e.toggle && value!=0 && value!=1))
            { status="設定値が範囲外です。変更していません。"; return false; }
        }
        for(const auto& e:entries)
        {
            const auto it=values.find(e.key);
            e.Write(it==values.end() ? e.initial : it->second);
        }
        status="保存した設定を読み込みました。";
        return true;
    }
    bool Save()
    {
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(),error);
        if(error) { status="保存先を作成できませんでした。"; return false; }
        auto temporary=path; temporary += L".tmp";
        std::ofstream file(temporary,std::ios::trunc);
        file.imbue(std::locale::classic());
        file<<"# WireAction tuning settings\nversion=1\n"<<std::setprecision(9);
        for(const auto& e:entries) file<<e.key<<'='<<e.Read()<<'\n';
        file.flush();
        const bool written=bool(file);
        file.close();
        if(!written || file.fail() || !MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        {
            std::filesystem::remove(temporary,error);
            status="保存に失敗しました。既存の設定は保持しています。";
            return false;
        }
        status="設定を保存しました。次回起動時にも反映されます。";
        return true;
    }
};
