// json.h — Minimal JSON parser (vendored, no external dependency).
//
// Rationale: nlohmann/json is not installed locally and the build must not
// depend on a network download. This parser covers exactly what the
// Armies of War data pack needs: objects (key order preserved), arrays,
// strings (with \u escapes incl. surrogate pairs, decoded to UTF-8),
// numbers (int64 when integral, double otherwise), booleans, null.
// It is intentionally small; it is NOT a general-purpose JSON library.
//
// Usage:
//   JsonValue v; std::string err;
//   if (!parseJson(text, v, err)) { /* err explains the failure */ }
//   const JsonValue* t = v.find("territories"); // object member lookup
//   int n = v.asInt(0);                         // with default
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace aow {

struct JsonValue {
    enum class Type { Null, Bool, Int, Double, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    int64_t integer = 0;
    double number = 0.0;
    std::string str;
    std::vector<JsonValue> array;
    // Object members kept in file order (deterministic iteration).
    std::vector<std::pair<std::string, JsonValue>> object;

    bool isNull() const { return type == Type::Null; }
    bool isBool() const { return type == Type::Bool; }
    bool isNumber() const { return type == Type::Int || type == Type::Double; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    const JsonValue* find(const std::string& key) const;
    const JsonValue* at(size_t i) const;
    size_t size() const;

    // Accessors with defaults (never throw).
    bool asBool(bool def = false) const;
    int64_t asInt(int64_t def = 0) const;
    double asDouble(double def = 0.0) const;
    std::string asString(const std::string& def = "") const;

    std::string dump(int indent = -1) const;  // compact when indent < 0
};

// Parses a whole JSON document. Returns false and fills `error` on failure.
bool parseJson(const std::string& text, JsonValue& out, std::string& error);

}  // namespace aow
