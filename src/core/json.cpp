#include "core/json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace nx::json {

namespace {
const Value kNull;
const std::string kEmptyString;

void appendIndent(std::string& out, int indent, int depth) {
    if (indent < 0) return;
    out.push_back('\n');
    out.append(static_cast<std::size_t>(indent * depth), ' ');
}

class Parser {
public:
    explicit Parser(const std::string& text) : s_(text) {}

    bool parseRoot(Value& out, std::string* err) {
        skipWs();
        if (!parseValue(out, 0)) {
            if (err) *err = error_.empty() ? "invalid json" : error_;
            return false;
        }
        skipWs();
        if (pos_ != s_.size()) {
            if (err) *err = "trailing characters after json value";
            return false;
        }
        return true;
    }

private:
    const std::string& s_;
    std::size_t pos_ = 0;
    std::string error_;
    static constexpr int kMaxDepth = 400;

    void skipWs() {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
            else break;
        }
    }

    bool fail(const std::string& msg) {
        if (error_.empty()) error_ = msg + " at offset " + std::to_string(pos_);
        return false;
    }

    bool parseValue(Value& out, int depth) {
        if (depth > kMaxDepth) return fail("nesting too deep");
        skipWs();
        if (pos_ >= s_.size()) return fail("unexpected end of input");
        const char c = s_[pos_];
        switch (c) {
        case '{': return parseObject(out, depth);
        case '[': return parseArray(out, depth);
        case '"': {
            std::string str;
            if (!parseString(str)) return false;
            out = Value(std::move(str));
            return true;
        }
        case 't':
            if (s_.compare(pos_, 4, "true") == 0) { pos_ += 4; out = Value(true); return true; }
            return fail("invalid literal");
        case 'f':
            if (s_.compare(pos_, 5, "false") == 0) { pos_ += 5; out = Value(false); return true; }
            return fail("invalid literal");
        case 'n':
            if (s_.compare(pos_, 4, "null") == 0) { pos_ += 4; out = Value(); return true; }
            return fail("invalid literal");
        default: return parseNumber(out);
        }
    }

    bool parseNumber(Value& out) {
        const std::size_t start = pos_;
        if (pos_ < s_.size() && (s_[pos_] == '-' || s_[pos_] == '+')) ++pos_;
        bool isFloat = false;
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c >= '0' && c <= '9') { ++pos_; }
            else if (c == '.' || c == 'e' || c == 'E' || c == '-' || c == '+') {
                if (c == '.' || c == 'e' || c == 'E') isFloat = true;
                ++pos_;
            } else break;
        }
        if (pos_ == start) return fail("invalid number");
        const std::string num = s_.substr(start, pos_ - start);
        if (isFloat) {
            char* end = nullptr;
            const double v = std::strtod(num.c_str(), &end);
            if (!end || *end != '\0' || !std::isfinite(v)) return fail("invalid float");
            out = Value(v);
        } else {
            char* end = nullptr;
            const long long v = std::strtoll(num.c_str(), &end, 10);
            if (!end || *end != '\0') return fail("invalid integer");
            out = Value(static_cast<int64_t>(v));
        }
        return true;
    }

    static void appendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(uint32_t& out) {
        if (pos_ + 4 > s_.size()) return fail("truncated unicode escape");
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return fail("invalid unicode escape");
        }
        out = v;
        return true;
    }

    bool parseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return fail("expected string");
        ++pos_;
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= s_.size()) return fail("truncated escape");
            const char e = s_[pos_++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                uint32_t cp = 0;
                if (!parseHex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 6 <= s_.size() && s_[pos_] == '\\' &&
                    s_[pos_ + 1] == 'u') {
                    pos_ += 2;
                    uint32_t low = 0;
                    if (!parseHex4(low)) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                }
                appendUtf8(out, cp);
                break;
            }
            default: return fail("invalid escape");
            }
        }
        return fail("unterminated string");
    }

    bool parseObject(Value& out, int depth) {
        ++pos_; // '{'
        out = Value::object();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
        while (true) {
            skipWs();
            std::string key;
            if (!parseString(key)) return false;
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') return fail("expected ':'");
            ++pos_;
            Value val;
            if (!parseValue(val, depth + 1)) return false;
            out[key] = std::move(val);
            skipWs();
            if (pos_ >= s_.size()) return fail("unterminated object");
            if (s_[pos_] == ',') { ++pos_; continue; }
            if (s_[pos_] == '}') { ++pos_; return true; }
            return fail("expected ',' or '}'");
        }
    }

    bool parseArray(Value& out, int depth) {
        ++pos_; // '['
        out = Value::array();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
        while (true) {
            Value val;
            if (!parseValue(val, depth + 1)) return false;
            out.push(std::move(val));
            skipWs();
            if (pos_ >= s_.size()) return fail("unterminated array");
            if (s_[pos_] == ',') { ++pos_; continue; }
            if (s_[pos_] == ']') { ++pos_; return true; }
            return fail("expected ',' or ']'");
        }
    }
};

} // namespace

int64_t Value::asInt(int64_t def) const {
    if (type_ == Type::Int) return i_;
    if (type_ == Type::Double) return static_cast<int64_t>(d_);
    return def;
}

double Value::asDouble(double def) const {
    if (type_ == Type::Double) return d_;
    if (type_ == Type::Int) return static_cast<double>(i_);
    return def;
}

const std::string& Value::asString() const {
    return type_ == Type::String ? s_ : kEmptyString;
}

Value& Value::operator[](const std::string& key) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        obj_.clear();
    }
    return obj_[key];
}

const Value& Value::operator[](const std::string& key) const {
    if (type_ != Type::Object) return kNull;
    const auto it = obj_.find(key);
    return it == obj_.end() ? kNull : it->second;
}

bool Value::contains(const std::string& key) const {
    return type_ == Type::Object && obj_.find(key) != obj_.end();
}

void Value::push(Value v) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        arr_.clear();
    }
    arr_.push_back(std::move(v));
}

std::size_t Value::size() const {
    if (type_ == Type::Array) return arr_.size();
    if (type_ == Type::Object) return obj_.size();
    if (type_ == Type::String) return s_.size();
    return 0;
}

Value& Value::operator[](std::size_t i) {
    static Value dummy;
    if (type_ != Type::Array || i >= arr_.size()) {
        dummy = Value();
        return dummy;
    }
    return arr_[i];
}

const Value& Value::operator[](std::size_t i) const {
    if (type_ != Type::Array || i >= arr_.size()) return kNull;
    return arr_[i];
}

void Value::escapeString(const std::string& s, std::string& out) {
    out.push_back('"');
    for (const unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
}

void Value::dumpTo(std::string& out, int indent, int depth) const {
    switch (type_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += b_ ? "true" : "false"; break;
    case Type::Int: out += std::to_string(i_); break;
    case Type::Double: {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.10g", d_);
        out += buf;
        break;
    }
    case Type::String: escapeString(s_, out); break;
    case Type::Array: {
        if (arr_.empty()) { out += "[]"; break; }
        out.push_back('[');
        for (std::size_t i = 0; i < arr_.size(); ++i) {
            if (i) out.push_back(',');
            appendIndent(out, indent, depth + 1);
            arr_[i].dumpTo(out, indent, depth + 1);
        }
        appendIndent(out, indent, depth);
        out.push_back(']');
        break;
    }
    case Type::Object: {
        if (obj_.empty()) { out += "{}"; break; }
        out.push_back('{');
        bool first = true;
        for (const auto& [k, v] : obj_) {
            if (!first) out.push_back(',');
            first = false;
            appendIndent(out, indent, depth + 1);
            escapeString(k, out);
            out.push_back(':');
            if (indent >= 0) out.push_back(' ');
            v.dumpTo(out, indent, depth + 1);
        }
        appendIndent(out, indent, depth);
        out.push_back('}');
        break;
    }
    }
}

std::string Value::dump(int indent) const {
    std::string out;
    out.reserve(128);
    dumpTo(out, indent, 0);
    return out;
}

bool Value::parse(const std::string& text, Value& out, std::string* error) {
    Parser p(text);
    return p.parseRoot(out, error);
}

} // namespace nx::json
