#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace lqol {

// Small, self-contained JSON value supporting JSONC comments (// and /* */) and trailing commas on read,
// and clean indented UTF-8 JSON on write. Preserves object key insertion order for human-friendly configs.
class JsonValue {
public:
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;

    JsonValue() = default;
    static JsonValue makeNull() { return JsonValue(); }
    static JsonValue makeBool(bool b) { JsonValue v; v.m_type = Type::Bool; v.m_bool = b; return v; }
    static JsonValue makeNumber(double n) { JsonValue v; v.m_type = Type::Number; v.m_num = n; return v; }
    static JsonValue makeInt(int64_t n) { return makeNumber(static_cast<double>(n)); }
    static JsonValue makeString(std::string s) { JsonValue v; v.m_type = Type::String; v.m_str = std::move(s); return v; }
    static JsonValue makeArray() { JsonValue v; v.m_type = Type::Array; return v; }
    static JsonValue makeObject() { JsonValue v; v.m_type = Type::Object; return v; }

    Type type() const { return m_type; }
    bool isNull() const { return m_type == Type::Null; }
    bool isBool() const { return m_type == Type::Bool; }
    bool isNumber() const { return m_type == Type::Number; }
    bool isString() const { return m_type == Type::String; }
    bool isArray() const { return m_type == Type::Array; }
    bool isObject() const { return m_type == Type::Object; }

    bool asBool(bool def = false) const { return isBool() ? m_bool : def; }
    double asNumber(double def = 0.0) const { return isNumber() ? m_num : def; }
    int64_t asInt(int64_t def = 0) const { return isNumber() ? static_cast<int64_t>(m_num) : def; }
    const std::string& asString() const { return m_str; }
    std::string asStringOr(const std::string& def) const { return isString() ? m_str : def; }

    const Array& asArray() const { return m_arr; }
    Array& asArray() { return m_arr; }
    const Object& asObject() const { return m_obj; }
    Object& asObject() { return m_obj; }

    void push(JsonValue v) {
        if (m_type != Type::Array) m_type = Type::Array;
        m_arr.push_back(std::move(v));
    }

    // Object helpers (order-preserving).
    const JsonValue* find(const std::string& key) const;
    JsonValue* find(const std::string& key);
    JsonValue& set(const std::string& key, JsonValue val);

    bool getBool(const std::string& key, bool def) const;
    double getNumber(const std::string& key, double def) const;
    int64_t getInt(const std::string& key, int64_t def) const;
    std::string getString(const std::string& key, const std::string& def) const;

    std::string dump(int indentSpaces = 2) const;
    static bool parse(const std::string& text, JsonValue* out, std::string* err = nullptr);

private:
    Type m_type = Type::Null;
    bool m_bool = false;
    double m_num = 0.0;
    std::string m_str;
    Array m_arr;
    Object m_obj;
};

}  // namespace lqol
