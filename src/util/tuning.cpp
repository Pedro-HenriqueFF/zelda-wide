// See tuning.h.
#include "util/tuning.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tuning {
const std::vector<Entry>& entries() {
    static const std::vector<Entry> table = {
#define ZW_TUNING_ENTRY(group, kind, name, def, lo, hi, desc) {group, #name, Kind::kind, (double)(def), (double)(lo), (double)(hi), desc},
        ZW_TUNING(ZW_TUNING_ENTRY)
#undef ZW_TUNING_ENTRY
    };
    return table;
}
}

double Tuning::get(size_t index) const {
    size_t k = 0; double r = 0;
#define ZW_TUNING_GET(group, kind, name, def, lo, hi, desc) if (k++ == index) r = (double)name;
    ZW_TUNING(ZW_TUNING_GET)
#undef ZW_TUNING_GET
    return r;
}

void Tuning::set(size_t index, double v) {
    size_t k = 0;
#define ZW_TUNING_SET(group, kind, name, def, lo, hi, desc) if (k++ == index) name = (tuning_type_##kind)v;
    ZW_TUNING(ZW_TUNING_SET)
#undef ZW_TUNING_SET
}

namespace tuning {
namespace {
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}
std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// One value: on/off words for a switch, a number otherwise, 0xRRGGBB or #RRGGBB for a colour. False = not understood.
bool readValue(const Entry& e, const std::string& text, double& out) {
    const std::string v = lower(text);
    if (e.kind == Kind::Bool) {
        if (v == "on" || v == "true" || v == "yes" || v == "1") { out = 1; return true; }
        if (v == "off" || v == "false" || v == "no" || v == "0") { out = 0; return true; }
        return false;
    }
    if (v.empty() || v.size() > 24) return false;
    if (e.kind == Kind::Color) {
        const char* s = v.c_str(); if (*s == '#') s++; else if (s[0] == '0' && s[1] == 'x') s += 2;
        if (std::strlen(s) != 6) return false;
        for (const char* p = s; *p; p++) if (!std::isxdigit((unsigned char)*p)) return false;
        out = (double)std::strtoul(s, nullptr, 16); return true;
    }
    char* end = nullptr; errno = 0;
    const double d = std::strtod(v.c_str(), &end);
    if (end == v.c_str() || *end != '\0' || errno == ERANGE || !std::isfinite(d)) return false;
    out = d; return true;
}

std::string showValue(const Entry& e, double v) {
    char b[48];
    if (e.kind == Kind::Bool) return v != 0 ? "on" : "off";
    if (e.kind == Kind::Color) { std::snprintf(b, sizeof b, "0x%06X", (unsigned)v & 0xFFFFFFu); return b; }
    if (e.kind == Kind::Int) { std::snprintf(b, sizeof b, "%d", (int)std::lround(v)); return b; }
    std::snprintf(b, sizeof b, "%g", v); return b;
}
}

bool parse(const std::string& text, Tuning& out, std::vector<std::string>& warnings) {
    if (text.size() > kMaxText) { warnings.push_back("settings file is too long (over 64 KB): ignored"); return false; }
    for (unsigned char c : text) if (c == 0) { warnings.push_back("settings file holds binary bytes: ignored"); return false; }
    Tuning t;                                           // defaults: a line removed from the file gets its default back
    const std::vector<Entry>& table = entries();
    size_t pos = 0; int lineNo = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos); if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos); pos = nl + 1; lineNo++;
        char where[40]; std::snprintf(where, sizeof where, "line %d: ", lineNo);
        const size_t semi = line.find(';');             // a comment after a value
        if (semi != std::string::npos && line.find('#') != 0) line.erase(semi);
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line.compare(0, 2, "//") == 0) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) { warnings.push_back(where + std::string("no '=' in \"") + line.substr(0, 40) + "\""); continue; }
        const std::string key = lower(trim(line.substr(0, eq))), val = trim(line.substr(eq + 1));
        size_t idx = table.size();
        for (size_t i = 0; i < table.size(); i++) if (key == table[i].name) { idx = i; break; }
        if (idx == table.size()) { warnings.push_back(where + std::string("unknown key \"") + key.substr(0, 40) + "\""); continue; }
        const Entry& e = table[idx];
        double d = 0;
        if (!readValue(e, val, d)) { warnings.push_back(where + key + ": cannot read \"" + val.substr(0, 30) + "\", kept " + showValue(e, t.get(idx))); continue; }
        if (e.kind == Kind::Color) d = std::min(d, 16777215.0);
        else if (d < e.lo || d > e.hi) {
            const double c = std::clamp(d, e.lo, e.hi);
            warnings.push_back(where + key + ": " + showValue(e, d) + " is outside " + showValue(e, e.lo) + " to " + showValue(e, e.hi) + ", using " + showValue(e, c));
            d = c;
        }
        if (e.kind == Kind::Int) d = std::round(d);
        t.set(idx, d);
    }
    out = t;
    return true;
}

std::string templateText(const Tuning& current) {
    std::string s = "# Zelda Wide settings. One 'key = value' per line; '#' or ';' starts a comment. The file is read when the program starts and\n"
                    "# again every time it is saved. A line you delete goes back to its default. Switches: on / off. Colours: 0xRRGGBB.\n";
    const std::vector<Entry>& table = entries();
    for (size_t i = 0; i < table.size(); i++) {
        const Entry& e = table[i];
        if (e.group[0]) s += std::string("\n# ---- ") + e.group + "\n";
        s += std::string("# ") + e.desc + " (default " + showValue(e, e.def);
        if (e.kind == Kind::Int || e.kind == Kind::Float) s += ", " + showValue(e, e.lo) + " to " + showValue(e, e.hi);
        s += std::string(")\n") + e.name + " = " + showValue(e, current.get(i)) + "\n";
    }
    return s;
}
}
