#pragma once

// Five named, user-level snapshots for each supported section.
// Stored outside patch/session state so slots are shared by patches and
// plugin instances. Version 2 adds a UTF-8 name token to each record while
// continuing to read the unnamed v1 format.
//
//   # Synth2+ effect configurations v2
//   FX 1 name=5761726d 77=1 78=10 79=64 80=40 81=90
//
// Names are hex-encoded UTF-8 so spaces and non-ASCII labels remain safe in
// this whitespace-delimited text format. Parameter IDs stay with their values.

#include <windows.h>

#include <atomic>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace oxo::wineffectslots {
inline constexpr int kSlotCount = 5;
inline constexpr const char* kFileName = "effect_config_slots.txt";
inline constexpr std::string_view kHeader = "# Synth2+ effect configurations v2";
inline constexpr std::string_view kLegacyHeader = "# Synth2+ effect configurations v1";

inline std::wstring DefaultSlotName(int slot) {
    return L"Slot " + std::to_wstring(slot);
}

namespace detail {
inline void TrimCarriageReturn(std::string& line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
}

inline bool ParseInt(std::string_view text, int& value) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

inline bool ParseHexByte(char high, char low, unsigned char& value) {
    const auto digit=[](char c)->int {
        if(c>='0' && c<='9') return c-'0';
        if(c>='a' && c<='f') return c-'a'+10;
        if(c>='A' && c<='F') return c-'A'+10;
        return -1;
    };
    const int a=digit(high), b=digit(low);
    if(a<0 || b<0) return false;
    value=static_cast<unsigned char>((a<<4)|b);
    return true;
}

inline bool EncodeName(std::wstring_view name, std::string& encoded) {
    encoded.clear();
    std::string utf8;
    if(!name.empty()) {
        const int length=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,
            name.data(),static_cast<int>(name.size()),nullptr,0,nullptr,nullptr);
        if(length<=0) return false;
        utf8.resize(static_cast<size_t>(length));
        if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,
            name.data(),static_cast<int>(name.size()),utf8.data(),length,nullptr,nullptr)!=length)
            return false;
    }
    static constexpr char hex[]="0123456789abcdef";
    encoded.reserve(utf8.size()*2);
    for(const unsigned char byte:utf8) {
        encoded.push_back(hex[byte>>4]);
        encoded.push_back(hex[byte&0x0F]);
    }
    return true;
}

inline bool DecodeName(std::string_view encoded, std::wstring& name) {
    if(encoded.size()%2) return false;
    std::string utf8(encoded.size()/2,'\0');
    for(size_t i=0;i<utf8.size();++i) {
        unsigned char byte=0;
        if(!ParseHexByte(encoded[i*2],encoded[i*2+1],byte)) return false;
        utf8[i]=static_cast<char>(byte);
    }
    if(utf8.empty()) {
        name.clear();
        return true;
    }
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,
        utf8.data(),static_cast<int>(utf8.size()),nullptr,0);
    if(length<=0) return false;
    name.resize(static_cast<size_t>(length));
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,
        utf8.data(),static_cast<int>(utf8.size()),name.data(),length)==length;
}

inline bool ParseIdentity(const std::string& line, std::string& section, int& slot) {
    std::istringstream input(line);
    return bool(input >> section >> slot);
}

inline bool ReadRecord(const std::string& line, std::string& section, int& slot,
                       std::map<int, int>& values, std::wstring* name = nullptr) {
    std::istringstream input(line);
    if (!(input >> section >> slot)) return false;
    std::string token;
    bool nameSeen=false;
    std::wstring parsedName;
    while (input >> token) {
        if(token.rfind("name=",0)==0) {
            if(nameSeen || !values.empty() ||
               !DecodeName(std::string_view(token).substr(5),parsedName))
                return false;
            nameSeen=true;
            continue;
        }
        const size_t equals=token.find('=');
        if(equals==std::string::npos) return false;
        int id=0,value=0;
        if(!ParseInt(std::string_view(token).substr(0,equals),id) ||
           !ParseInt(std::string_view(token).substr(equals+1),value) ||
           !values.emplace(id,value).second)
            return false;
    }
    if(values.empty()) return false;
    if(name) *name=(nameSeen && !parsedName.empty())?parsedName:DefaultSlotName(slot);
    return true;
}

class SaveMutex {
public:
    SaveMutex() : handle_(CreateMutexW(nullptr, FALSE, L"Local\\OxoSynth2_EffectConfigSlots_v1")) {
        if (!handle_) return;
        const DWORD result = WaitForSingleObject(handle_, 5000);
        acquired_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        if (!acquired_) {
            CloseHandle(handle_);
            handle_ = nullptr;
        }
    }
    ~SaveMutex() {
        if (handle_) {
            if (acquired_) ReleaseMutex(handle_);
            CloseHandle(handle_);
        }
    }
    explicit operator bool() const { return acquired_; }

private:
    HANDLE handle_ = nullptr;
    bool acquired_ = false;
};

inline bool IdentityMatches(const std::string& line, std::string_view wantedSection, int wantedSlot) {
    std::string section;
    int slot = 0;
    return ParseIdentity(line, section, slot) && section == wantedSection && slot == wantedSlot;
}
} // namespace detail

inline bool ReadSlot(const std::filesystem::path& path, std::string_view section, int slot,
                     const std::vector<int>& parameterIds, std::vector<int>& output,
                     std::wstring* outputName = nullptr) {
    output.clear();
    if(outputName) outputName->clear();
    if(slot<1 || slot>kSlotCount || section.empty() || parameterIds.empty()) return false;

    std::ifstream file(path,std::ios::binary);
    if(!file) return false;
    std::string header;
    if(!std::getline(file,header)) return false;
    detail::TrimCarriageReturn(header);
    if(header!=kHeader && header!=kLegacyHeader) return false;

    bool found=false;
    std::vector<int> values;
    std::wstring name;
    std::string line;
    while(std::getline(file,line)) {
        detail::TrimCarriageReturn(line);
        std::string rowSection;
        int rowSlot=0;
        std::map<int,int> parsed;
        std::wstring parsedName;
        if(!detail::ReadRecord(line,rowSection,rowSlot,parsed,&parsedName) ||
           rowSection!=section || rowSlot!=slot)
            continue;
        if(found) return false;
        values.reserve(parameterIds.size());
        for(const int id:parameterIds) {
            const auto it=parsed.find(id);
            if(it==parsed.end()) return false;
            values.push_back(it->second);
        }
        name=std::move(parsedName);
        found=true;
    }
    if(!found || file.bad()) return false;
    output=std::move(values);
    if(outputName) *outputName=std::move(name);
    return true;
}

inline bool HasSlot(const std::filesystem::path& path,std::string_view section,int slot,
                    const std::vector<int>& parameterIds) {
    std::vector<int> ignored;
    return ReadSlot(path,section,slot,parameterIds,ignored);
}

inline bool SaveSlot(const std::filesystem::path& path,std::string_view section,int slot,
                     const std::vector<int>& parameterIds,const std::vector<int>& values,
                     const std::wstring& requestedName) {
    if(slot<1 || slot>kSlotCount || section.empty() || parameterIds.empty() ||
       parameterIds.size()!=values.size())
        return false;

    const std::wstring name=requestedName.empty()?DefaultSlotName(slot):requestedName;
    std::string encodedName;
    if(!detail::EncodeName(name,encodedName)) return false;

    detail::SaveMutex mutex;
    if(!mutex) return false;

    std::vector<std::string> retained;
    std::error_code ec;
    const bool exists=std::filesystem::exists(path,ec);
    if(ec) return false;
    if(exists) {
        std::ifstream existing(path,std::ios::binary);
        if(!existing) return false;
        std::string header;
        if(!std::getline(existing,header)) return false;
        detail::TrimCarriageReturn(header);
        if(header!=kHeader && header!=kLegacyHeader) return false;
        std::string line;
        while(std::getline(existing,line)) {
            detail::TrimCarriageReturn(line);
            if(!detail::IdentityMatches(line,section,slot))
                retained.push_back(std::move(line));
        }
        if(existing.bad()) return false;
    }

    if(!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(),ec);
        if(ec) return false;
    }

    static std::atomic<unsigned long long> sequence{0};
    const auto suffix=std::to_wstring(GetCurrentProcessId())+L"."+
                      std::to_wstring(GetTickCount64())+L"."+
                      std::to_wstring(++sequence);
    std::filesystem::path temporary=path;
    temporary+=L".tmp."+suffix;
    {
        std::ofstream file(temporary,std::ios::binary|std::ios::trunc);
        if(!file) return false;
        file<<kHeader<<'\n';
        for(const auto& line:retained) file<<line<<'\n';
        file<<section<<' '<<slot<<" name="<<encodedName;
        for(size_t i=0;i<parameterIds.size();++i)
            file<<' '<<parameterIds[i]<<'='<<values[i];
        file<<'\n';
        file.flush();
        if(!file) {
            file.close();
            std::filesystem::remove(temporary,ec);
            return false;
        }
    }

    if(!MoveFileExW(temporary.c_str(),path.c_str(),
                    MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary,ec);
        return false;
    }
    return true;
}

inline bool SaveSlot(const std::filesystem::path& path,std::string_view section,int slot,
                     const std::vector<int>& parameterIds,const std::vector<int>& values) {
    return SaveSlot(path,section,slot,parameterIds,values,DefaultSlotName(slot));
}
} // namespace oxo::wineffectslots
