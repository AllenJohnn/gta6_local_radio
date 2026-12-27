#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace lr {

constexpr int kMaxStations = 32;
constexpr uint32_t kSampleRate = 48000;
constexpr size_t kBlockFrames = 256;
constexpr int kIconDim = 256;
constexpr size_t kIconBytes = kIconDim * kIconDim * 4;

// ---- JOAAT (Jenkins one-at-a-time, ASCII lowercase) ----
inline uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + 32);
        h += c;
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

// ---- UTF-8 / UTF-16 helpers ----
inline std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

inline std::string trim(std::string s) {
    auto not_ws = [](unsigned char c) { return c > ' '; };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_ws));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_ws).base(), s.end());
    return s;
}

inline std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    return s;
}

// ---- Minimal SHA-256 (for exact game-code verification) ----
inline std::array<uint8_t, 32> sha256(const uint8_t* data, size_t len) {
    static constexpr uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    auto rotr = [](uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); };
    uint32_t h[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };

    size_t padded = ((len + 9 + 63) / 64) * 64;
    std::vector<uint8_t> buf(padded, 0);
    if (len) std::memcpy(buf.data(), data, len);
    buf[len] = 0x80;
    uint64_t bits = static_cast<uint64_t>(len) * 8;
    for (int i = 0; i < 8; ++i) buf[padded - 1 - i] = static_cast<uint8_t>((bits >> (i * 8)) & 0xff);

    for (size_t off = 0; off < padded; off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            const uint8_t* p = buf.data() + off + i * 4;
            w[i] = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::array<uint8_t, 32> out{};
    for (int i = 0; i < 8; ++i) {
        out[i * 4 + 0] = static_cast<uint8_t>((h[i] >> 24) & 0xff);
        out[i * 4 + 1] = static_cast<uint8_t>((h[i] >> 16) & 0xff);
        out[i * 4 + 2] = static_cast<uint8_t>((h[i] >> 8) & 0xff);
        out[i * 4 + 3] = static_cast<uint8_t>(h[i] & 0xff);
    }
    return out;
}

// ---- Safe filesystem path helpers ----
inline bool path_has_parent_ref(const std::filesystem::path& p) {
    for (const auto& part : p) {
        if (part == L"..") return true;
    }
    return false;
}

inline bool is_path_within(const std::filesystem::path& child, const std::filesystem::path& root) {
    std::error_code ec;
    auto norm_root = root.lexically_normal();
    auto norm_child = child.lexically_normal();
    if (norm_root.empty() || norm_child.empty()) return false;

    // Prefer weak canonicalization when paths exist so symlinks/junctions cannot escape root.
    auto canon_root = std::filesystem::weakly_canonical(norm_root, ec);
    if (!ec && !canon_root.empty()) norm_root = canon_root;
    ec.clear();
    auto canon_child = std::filesystem::weakly_canonical(norm_child, ec);
    if (!ec && !canon_child.empty()) norm_child = canon_child;

    std::wstring wr = norm_root.wstring();
    std::wstring wc = norm_child.wstring();
    while (wr.size() > 1 && (wr.back() == L'\\' || wr.back() == L'/')) wr.pop_back();
    while (wc.size() > 1 && (wc.back() == L'\\' || wc.back() == L'/')) wc.pop_back();
    if (wr.empty() || wc.size() < wr.size()) return false;

    for (size_t i = 0; i < wr.size(); ++i) {
        wchar_t a = std::towlower(wr[i]);
        wchar_t b = std::towlower(wc[i]);
        if (a == L'/') a = L'\\';
        if (b == L'/') b = L'\\';
        if (a != b) return false;
    }
    if (wc.size() == wr.size()) return true;
    return wc[wr.size()] == L'\\' || wc[wr.size()] == L'/' || wr.back() == L'\\' || wr.back() == L'/';
}

inline std::filesystem::path safe_resolve_path(const std::filesystem::path& base,
                                               const std::string& raw,
                                               bool allow_absolute = true) {
    std::string cleaned = trim(raw);
    if (cleaned.empty()) return {};
    // Reject embedded NUL or control characters
    for (unsigned char c : cleaned) {
        if (c < 0x20) return {};
    }
    std::wstring w = utf8_to_wide(cleaned);
    if (w.empty()) return {};
    std::filesystem::path p(w);
    if (p.is_absolute()) {
        if (!allow_absolute || path_has_parent_ref(p)) return {};
        return p.lexically_normal();
    }
    if (path_has_parent_ref(p)) return {};
    std::filesystem::path resolved = (base / p).lexically_normal();
    if (!is_path_within(resolved, base)) return {};
    return resolved;
}

// ---- Simple flat/sectioned INI parser ----
using IniMap = std::unordered_map<std::string, std::string>;

inline IniMap parse_ini(const std::filesystem::path& path) {
    IniMap out;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return out;
    auto fsize = std::filesystem::file_size(path, ec);
    if (ec || fsize > 2ULL * 1024ULL * 1024ULL) return out;
    std::ifstream f(path);
    if (!f) return out;
    std::string line, section;
    size_t lines_read = 0;
    while (std::getline(f, line) && lines_read++ < 16384) {
        if (line.size() >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
            line.erase(0, 3);
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = to_lower_ascii(trim(line.substr(1, line.size() - 2)));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = to_lower_ascii(trim(line.substr(0, eq)));
        if (key.empty()) continue;
        std::string val = trim(line.substr(eq + 1));
        if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') || (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
        }
        out[section.empty() ? key : (section + "." + key)] = val;
        out[key] = val; // also accessible without section prefix
    }
    return out;
}

// ---- Thread-safe rotating logger (radio.log -> radio.log.1 .. radio.log.N) ----
enum class LogLevel { Info, Warn, Error };

class Logger {
public:
    static constexpr uint64_t kDefaultMaxBytes = 2ULL * 1024ULL * 1024ULL; // 2 MB
    static constexpr int kDefaultMaxBackups = 3;

    static void init(const std::filesystem::path& log_path,
                     uint64_t max_bytes = kDefaultMaxBytes,
                     int max_backups = kDefaultMaxBackups) {
        std::lock_guard<std::mutex> lk(mu());
        try {
            path() = log_path;
            max_bytes_() = (max_bytes >= 4096) ? max_bytes : 4096;
            max_backups_() = std::clamp(max_backups, 1, 10);
            current_bytes_() = 0;

            std::error_code ec;
            if (!log_path.parent_path().empty()) {
                std::filesystem::create_directories(log_path.parent_path(), ec);
            }
            // Rotate existing non-empty log so prior session errors remain inspectable
            if (std::filesystem::is_regular_file(log_path, ec)) {
                auto sz = std::filesystem::file_size(log_path, ec);
                if (!ec && sz > 0) {
                    rotate_locked();
                }
            }
            std::ofstream f(log_path, std::ios::binary | std::ios::trunc);
        } catch (...) {
            // Never let logging throw
        }
    }

    static void write(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vwrite(LogLevel::Info, fmt, ap);
        va_end(ap);
    }

    static void warn(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vwrite(LogLevel::Warn, fmt, ap);
        va_end(ap);
    }

    static void error(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vwrite(LogLevel::Error, fmt, ap);
        va_end(ap);
    }

    static void set_min_level(LogLevel lvl) {
        std::lock_guard<std::mutex> lk(mu());
        min_level_() = lvl;
    }

    static LogLevel min_level() {
        std::lock_guard<std::mutex> lk(mu());
        return min_level_();
    }

    static void set_max_bytes(uint64_t max_bytes) {
        std::lock_guard<std::mutex> lk(mu());
        max_bytes_() = (max_bytes >= 4096) ? max_bytes : 4096;
    }

    static void vwrite(LogLevel level, const char* fmt, va_list ap) {
        {
            std::lock_guard<std::mutex> lk(mu());
            if (static_cast<int>(level) < static_cast<int>(min_level_())) return;
        }
        char buf[1024];
        vsnprintf(buf, sizeof(buf), fmt, ap);
        buf[sizeof(buf) - 1] = '\0';

        const char* tag = "";
        if (level == LogLevel::Warn) tag = "[WARN] ";
        else if (level == LogLevel::Error) tag = "[ERROR] ";

        std::lock_guard<std::mutex> lk(mu());
        try {
            if (path().empty()) return;

            SYSTEMTIME st;
            GetLocalTime(&st);
            char ts[32];
            snprintf(ts, sizeof(ts), "%02u:%02u:%02u.%03u ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

            std::string line;
            line.reserve(std::strlen(ts) + std::strlen(tag) + std::strlen(buf) + 2);
            line.append(ts);
            line.append(tag);
            line.append(buf);
            line.push_back('\n');

            if (current_bytes_() > 0 && current_bytes_() + line.size() > max_bytes_()) {
                rotate_locked();
            }

            std::ofstream f(path(), std::ios::binary | std::ios::app);
            if (!f) return;
            f.write(line.data(), static_cast<std::streamsize>(line.size()));
            if (f.good()) {
                current_bytes_() += line.size();
            }
        } catch (...) {
            // Never let logging throw
        }
    }

    static std::filesystem::path current_path() {
        std::lock_guard<std::mutex> lk(mu());
        return path();
    }

private:
    static void rotate_locked() {
        const auto& p = path();
        const int backups = max_backups_();
        std::error_code ec;

        // Remove oldest backup
        auto oldest = p;
        oldest += L"." + std::to_wstring(backups);
        std::filesystem::remove(oldest, ec);

        // Shift backups up: .2 -> .3, .1 -> .2
        for (int i = backups - 1; i >= 1; --i) {
            auto src = p;
            src += L"." + std::to_wstring(i);
            auto dst = p;
            dst += L"." + std::to_wstring(i + 1);
            ec.clear();
            if (std::filesystem::exists(src, ec)) {
                ec.clear();
                std::filesystem::rename(src, dst, ec);
            }
        }

        // Current log -> .1
        auto first = p;
        first += L".1";
        ec.clear();
        if (std::filesystem::exists(p, ec)) {
            ec.clear();
            std::filesystem::rename(p, first, ec);
            if (ec) {
                MoveFileExW(p.c_str(), first.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
        }
        current_bytes_() = 0;
    }

    static std::mutex& mu() { static std::mutex m; return m; }
    static std::filesystem::path& path() { static std::filesystem::path p; return p; }
    static uint64_t& max_bytes_() { static uint64_t v = kDefaultMaxBytes; return v; }
    static int& max_backups_() { static int v = kDefaultMaxBackups; return v; }
    static uint64_t& current_bytes_() { static uint64_t v = 0; return v; }
    static LogLevel& min_level_() { static LogLevel v = LogLevel::Info; return v; }
};

inline void log_msg(const std::string& s) { Logger::write("%s", s.c_str()); }

// ---- Module directory helper ----
inline std::filesystem::path module_dir(HMODULE mod) {
    wchar_t buf[1024]{};
    DWORD n = GetModuleFileNameW(mod, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0) return std::filesystem::current_path();
    return std::filesystem::path(std::wstring(buf, n)).parent_path();
}

} // namespace lr
