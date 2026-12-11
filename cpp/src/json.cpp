// json.cpp — Minimal JSON parser. See json.h for the contract.
#include "json.h"

#include <cctype>
#include <cmath>
#include <cstdio>

namespace aow {

const JsonValue* JsonValue::find(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : object) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

const JsonValue* JsonValue::at(size_t i) const {
    if (type != Type::Array || i >= array.size()) return nullptr;
    return &array[i];
}

size_t JsonValue::size() const {
    if (type == Type::Array) return array.size();
    if (type == Type::Object) return object.size();
    return 0;
}

bool JsonValue::asBool(bool def) const {
    return type == Type::Bool ? boolean : def;
}

int64_t JsonValue::asInt(int64_t def) const {
    if (type == Type::Int) return integer;
    if (type == Type::Double) return static_cast<int64_t>(number);
    return def;
}

double JsonValue::asDouble(double def) const {
    if (type == Type::Double) return number;
    if (type == Type::Int) return static_cast<double>(integer);
    return def;
}

std::string JsonValue::asString(const std::string& def) const {
    return type == Type::String ? str : def;
}

namespace {

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

class Parser {
   public:
    Parser(const std::string& text) : s_(text) {}

    bool parse(JsonValue& out, std::string& error) {
        skipWs();
        if (!parseValue(out, error)) return false;
        skipWs();
        if (pos_ != s_.size()) {
            error = "trailing characters after JSON value at offset " + std::to_string(pos_);
            return false;
        }
        return true;
    }

   private:
    const std::string& s_;
    size_t pos_ = 0;

    void skipWs() {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool fail(std::string& error, const std::string& msg) {
        error = msg + " at offset " + std::to_string(pos_);
        return false;
    }

    bool parseValue(JsonValue& out, std::string& error) {
        if (pos_ >= s_.size()) return fail(error, "unexpected end of input");
        char c = s_[pos_];
        if (c == '{') return parseObject(out, error);
        if (c == '[') return parseArray(out, error);
        if (c == '"') {
            std::string str;
            if (!parseString(str, error)) return false;
            out.type = JsonValue::Type::String;
            out.str = std::move(str);
            return true;
        }
        if (c == 't') return parseLiteral("true", JsonValue::Type::Bool, true, out, error);
        if (c == 'f') return parseLiteral("false", JsonValue::Type::Bool, false, out, error);
        if (c == 'n') return parseLiteral("null", JsonValue::Type::Null, false, out, error);
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out, error);
        return fail(error, std::string("unexpected character '") + c + "'");
    }

    bool parseLiteral(const char* word, JsonValue::Type type, bool b, JsonValue& out,
                      std::string& error) {
        size_t n = std::char_traits<char>::length(word);
        if (s_.compare(pos_, n, word) != 0) return fail(error, "invalid literal");
        pos_ += n;
        out.type = type;
        out.boolean = b;
        return true;
    }

    bool parseNumber(JsonValue& out, std::string& error) {
        size_t start = pos_;
        if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
        bool isDouble = false;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            isDouble = true;
            ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            isDouble = true;
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        std::string num = s_.substr(start, pos_ - start);
        if (num.empty() || num == "-") return fail(error, "invalid number");
        try {
            if (isDouble) {
                out.type = JsonValue::Type::Double;
                out.number = std::stod(num);
            } else {
                out.type = JsonValue::Type::Int;
                out.integer = std::stoll(num);
            }
        } catch (...) {
            return fail(error, "number out of range");
        }
        return true;
    }

    bool parseHex4(uint32_t& cp, std::string& error) {
        if (pos_ + 4 > s_.size()) return fail(error, "truncated \\u escape");
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            cp <<= 4;
            if (c >= '0' && c <= '9') {
                cp |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                cp |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                cp |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return fail(error, "invalid hex digit in \\u escape");
            }
        }
        return true;
    }

    bool parseString(std::string& out, std::string& error) {
        // Assumes s_[pos_] == '"'.
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) break;
                char e = s_[pos_++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parseHex4(cp, error)) return false;
                        // Surrogate pair.
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 1 < s_.size() &&
                            s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t lo = 0;
                            if (!parseHex4(lo, error)) return false;
                            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                appendUtf8(out, 0xFFFD);
                                cp = lo;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default:
                        return fail(error, std::string("invalid escape '\\") + e + "'");
                }
            } else if (static_cast<unsigned char>(c) < 0x20) {
                return fail(error, "unescaped control character in string");
            } else {
                out += c;
            }
        }
        return fail(error, "unterminated string");
    }

    bool parseArray(JsonValue& out, std::string& error) {
        ++pos_;  // '['
        out.type = JsonValue::Type::Array;
        out.array.clear();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            skipWs();
            JsonValue item;
            if (!parseValue(item, error)) return false;
            out.array.push_back(std::move(item));
            skipWs();
            if (pos_ >= s_.size()) return fail(error, "unterminated array");
            if (s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            if (s_[pos_] != ',') return fail(error, "expected ',' or ']' in array");
            ++pos_;
        }
    }

    bool parseObject(JsonValue& out, std::string& error) {
        ++pos_;  // '{'
        out.type = JsonValue::Type::Object;
        out.object.clear();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != '"') {
                return fail(error, "expected string key in object");
            }
            std::string key;
            if (!parseString(key, error)) return false;
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') {
                return fail(error, "expected ':' in object");
            }
            ++pos_;
            skipWs();
            JsonValue value;
            if (!parseValue(value, error)) return false;
            out.object.emplace_back(std::move(key), std::move(value));
            skipWs();
            if (pos_ >= s_.size()) return fail(error, "unterminated object");
            if (s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            if (s_[pos_] != ',') return fail(error, "expected ',' or '}' in object");
            ++pos_;
        }
    }
};

void dumpInto(const JsonValue& v, std::string& out, int indent, int depth) {
    switch (v.type) {
        case JsonValue::Type::Null: out += "null"; break;
        case JsonValue::Type::Bool: out += v.boolean ? "true" : "false"; break;
        case JsonValue::Type::Int: out += std::to_string(v.integer); break;
        case JsonValue::Type::Double: {
            char buf[40];
            std::snprintf(buf, sizeof(buf), "%.17g", v.number);
            out += buf;
            break;
        }
        case JsonValue::Type::String: {
            out += '"';
            for (char c : v.str) {
                switch (c) {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\b': out += "\\b"; break;
                    case '\f': out += "\\f"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default: out += c; break;
                }
            }
            out += '"';
            break;
        }
        case JsonValue::Type::Array: {
            out += '[';
            for (size_t i = 0; i < v.array.size(); ++i) {
                if (i) out += ", ";
                dumpInto(v.array[i], out, indent, depth + 1);
            }
            out += ']';
            break;
        }
        case JsonValue::Type::Object: {
            out += '{';
            for (size_t i = 0; i < v.object.size(); ++i) {
                if (i) out += ", ";
                JsonValue key;
                key.type = JsonValue::Type::String;
                key.str = v.object[i].first;
                dumpInto(key, out, indent, depth + 1);
                out += ": ";
                dumpInto(v.object[i].second, out, indent, depth + 1);
            }
            out += '}';
            break;
        }
    }
}

}  // namespace

std::string JsonValue::dump(int /*indent*/) const {
    std::string out;
    dumpInto(*this, out, -1, 0);
    return out;
}

bool parseJson(const std::string& text, JsonValue& out, std::string& error) {
    Parser p(text);
    return p.parse(out, error);
}

}  // namespace aow
