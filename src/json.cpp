#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace lqol {
namespace {

struct Parser {
    const std::string& s;
    size_t i = 0;
    std::string err;

    explicit Parser(const std::string& text) : s(text) {}

    bool fail(const char* why) {
        if (err.empty()) {
            char buf[128];
            std::snprintf(buf, sizeof buf, "%s at byte %zu", why, i);
            err = buf;
        }
        return false;
    }

    void skipWsAndComments() {
        for (;;) {
            while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
            if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '/') {
                i += 2;
                while (i < s.size() && s[i] != '\n') ++i;
                continue;
            }
            if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '*') {
                i += 2;
                while (i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/')) ++i;
                if (i + 1 < s.size()) i += 2;
                continue;
            }
            break;
        }
    }

    static void appendUtf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) {
            out.push_back(char(cp));
        } else if (cp < 0x800) {
            out.push_back(char(0xC0 | (cp >> 6)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(char(0xE0 | (cp >> 12)));
            out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(char(0xF0 | (cp >> 18)));
            out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(uint32_t* out) {
        if (i + 4 > s.size()) return fail("truncated \\u escape");
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') v |= uint32_t(10 + c - 'A');
            else return fail("invalid hex digit in \\u escape");
        }
        *out = v;
        return true;
    }

    bool parseString(std::string* out) {
        if (i >= s.size() || s[i] != '"') return fail("expected '\"'");
        ++i;
        std::string r;
        while (i < s.size()) {
            const char c = s[i++];
            if (c == '"') {
                *out = std::move(r);
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) return fail("control char in string");
            if (c != '\\') {
                r.push_back(c);
                continue;
            }
            if (i >= s.size()) return fail("truncated escape");
            const char e = s[i++];
            switch (e) {
            case '"': r.push_back('"'); break;
            case '\\': r.push_back('\\'); break;
            case '/': r.push_back('/'); break;
            case 'b': r.push_back('\b'); break;
            case 'f': r.push_back('\f'); break;
            case 'n': r.push_back('\n'); break;
            case 'r': r.push_back('\r'); break;
            case 't': r.push_back('\t'); break;
            case 'u': {
                uint32_t cp = 0;
                if (!parseHex4(&cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 2 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    i += 2;
                    uint32_t low = 0;
                    if (!parseHex4(&low)) return false;
                    if (low >= 0xDC00 && low <= 0xDFFF) {
                        cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                    }
                }
                appendUtf8(r, cp);
                break;
            }
            default:
                return fail("invalid escape sequence");
            }
        }
        return fail("unterminated string");
    }

    bool parseNumber(double* out) {
        const size_t start = i;
        if (i < s.size() && s[i] == '-') ++i;
        if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("invalid number");
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
        if (i < s.size() && s[i] == '.') {
            ++i;
            if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("invalid fraction");
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
        }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            ++i;
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
            if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("invalid exponent");
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
        }
        const std::string tok = s.substr(start, i - start);
        char* end = nullptr;
        const double v = std::strtod(tok.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) return fail("number out of range");
        *out = v;
        return true;
    }

    bool parseLiteral(const char* lit) {
        const size_t n = std::strlen(lit);
        if (s.compare(i, n, lit) != 0) return fail("unexpected token");
        i += n;
        return true;
    }

    bool parseValue(JsonValue* out, int depth) {
        if (depth > 64) return fail("max JSON nesting depth exceeded");
        skipWsAndComments();
        if (i >= s.size()) return fail("unexpected end of JSON");
        const char c = s[i];
        if (c == 'n') {
            if (!parseLiteral("null")) return false;
            *out = JsonValue::makeNull();
            return true;
        }
        if (c == 't') {
            if (!parseLiteral("true")) return false;
            *out = JsonValue::makeBool(true);
            return true;
        }
        if (c == 'f') {
            if (!parseLiteral("false")) return false;
            *out = JsonValue::makeBool(false);
            return true;
        }
        if (c == '"') {
            std::string str;
            if (!parseString(&str)) return false;
            *out = JsonValue::makeString(std::move(str));
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            double num = 0.0;
            if (!parseNumber(&num)) return false;
            *out = JsonValue::makeNumber(num);
            return true;
        }
        if (c == '[') {
            ++i;
            JsonValue arr = JsonValue::makeArray();
            skipWsAndComments();
            if (i < s.size() && s[i] == ']') {
                ++i;
                *out = std::move(arr);
                return true;
            }
            for (;;) {
                JsonValue elem;
                if (!parseValue(&elem, depth + 1)) return false;
                arr.push(std::move(elem));
                skipWsAndComments();
                if (i >= s.size()) return fail("unterminated array");
                if (s[i] == ',') {
                    ++i;
                    skipWsAndComments();
                    if (i < s.size() && s[i] == ']') {
                        ++i;
                        *out = std::move(arr);
                        return true;
                    }
                    continue;
                }
                if (s[i] == ']') {
                    ++i;
                    *out = std::move(arr);
                    return true;
                }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '{') {
            ++i;
            JsonValue obj = JsonValue::makeObject();
            skipWsAndComments();
            if (i < s.size() && s[i] == '}') {
                ++i;
                *out = std::move(obj);
                return true;
            }
            for (;;) {
                skipWsAndComments();
                std::string key;
                if (!parseString(&key)) return false;
                skipWsAndComments();
                if (i >= s.size() || s[i] != ':') return fail("expected ':'");
                ++i;
                JsonValue val;
                if (!parseValue(&val, depth + 1)) return false;
                obj.set(key, std::move(val));
                skipWsAndComments();
                if (i >= s.size()) return fail("unterminated object");
                if (s[i] == ',') {
                    ++i;
                    skipWsAndComments();
                    if (i < s.size() && s[i] == '}') {
                        ++i;
                        *out = std::move(obj);
                        return true;
                    }
                    continue;
                }
                if (s[i] == '}') {
                    ++i;
                    *out = std::move(obj);
                    return true;
                }
                return fail("expected ',' or '}'");
            }
        }
        return fail("unexpected character");
    }
};

void escapeString(std::string& out, const std::string& s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", unsigned(c));
                out += buf;
            } else {
                out.push_back(char(c));
            }
            break;
        }
    }
    out.push_back('"');
}

void dumpRec(std::string& out, const JsonValue& v, int indent, int level) {
    switch (v.type()) {
    case JsonValue::Type::Null:
        out += "null";
        break;
    case JsonValue::Type::Bool:
        out += v.asBool() ? "true" : "false";
        break;
    case JsonValue::Type::Number: {
        const double d = v.asNumber();
        char buf[64];
        if (!std::isfinite(d)) {
            out += "0";
        } else if (std::fabs(d - std::round(d)) < 1e-9 && std::fabs(d) < 9e15) {
            std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(std::llround(d)));
            out += buf;
        } else {
            std::snprintf(buf, sizeof buf, "%.6g", d);
            out += buf;
        }
        break;
    }
    case JsonValue::Type::String:
        escapeString(out, v.asString());
        break;
    case JsonValue::Type::Array: {
        const auto& a = v.asArray();
        if (a.empty()) {
            out += "[]";
            break;
        }
        out += "[";
        if (indent > 0) out.push_back('\n');
        for (size_t i = 0; i < a.size(); ++i) {
            if (indent > 0) out.append(size_t((level + 1) * indent), ' ');
            dumpRec(out, a[i], indent, level + 1);
            if (i + 1 < a.size()) out.push_back(',');
            if (indent > 0) out.push_back('\n');
        }
        if (indent > 0) out.append(size_t(level * indent), ' ');
        out += "]";
        break;
    }
    case JsonValue::Type::Object: {
        const auto& o = v.asObject();
        if (o.empty()) {
            out += "{}";
            break;
        }
        out += "{";
        if (indent > 0) out.push_back('\n');
        for (size_t i = 0; i < o.size(); ++i) {
            if (indent > 0) out.append(size_t((level + 1) * indent), ' ');
            escapeString(out, o[i].first);
            out += (indent > 0) ? ": " : ":";
            dumpRec(out, o[i].second, indent, level + 1);
            if (i + 1 < o.size()) out.push_back(',');
            if (indent > 0) out.push_back('\n');
        }
        if (indent > 0) out.append(size_t(level * indent), ' ');
        out += "}";
        break;
    }
    }
}

}  // namespace

const JsonValue* JsonValue::find(const std::string& key) const {
    if (m_type != Type::Object) return nullptr;
    for (const auto& kv : m_obj) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

JsonValue* JsonValue::find(const std::string& key) {
    if (m_type != Type::Object) return nullptr;
    for (auto& kv : m_obj) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

JsonValue& JsonValue::set(const std::string& key, JsonValue val) {
    if (m_type != Type::Object) {
        m_type = Type::Object;
        m_obj.clear();
    }
    for (auto& kv : m_obj) {
        if (kv.first == key) {
            kv.second = std::move(val);
            return kv.second;
        }
    }
    m_obj.emplace_back(key, std::move(val));
    return m_obj.back().second;
}

bool JsonValue::getBool(const std::string& key, bool def) const {
    const JsonValue* v = find(key);
    return (v && v->isBool()) ? v->asBool() : def;
}

double JsonValue::getNumber(const std::string& key, double def) const {
    const JsonValue* v = find(key);
    return (v && v->isNumber()) ? v->asNumber() : def;
}

int64_t JsonValue::getInt(const std::string& key, int64_t def) const {
    const JsonValue* v = find(key);
    return (v && v->isNumber()) ? v->asInt() : def;
}

std::string JsonValue::getString(const std::string& key, const std::string& def) const {
    const JsonValue* v = find(key);
    return (v && v->isString()) ? v->asString() : def;
}

std::string JsonValue::dump(int indentSpaces) const {
    std::string out;
    dumpRec(out, *this, indentSpaces, 0);
    if (indentSpaces > 0) out.push_back('\n');
    return out;
}

bool JsonValue::parse(const std::string& text, JsonValue* out, std::string* err) {
    Parser p(text);
    // Strip optional UTF-8 BOM
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        p.i = 3;
    }
    JsonValue val;
    if (!p.parseValue(&val, 0)) {
        if (err) *err = p.err;
        return false;
    }
    p.skipWsAndComments();
    if (p.i != text.size()) {
        p.fail("trailing characters after JSON value");
        if (err) *err = p.err;
        return false;
    }
    *out = std::move(val);
    return true;
}

}  // namespace lqol
