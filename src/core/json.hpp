// NexusTransfer — 轻量 JSON 值类型（自研，用于核心层序列化与协议编解码，不依赖 Qt）
// 支持 object / array / string / number / bool / null 的解析与序列化。
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

namespace nx::json {

class Value {
public:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : type_(Type::Bool), b_(b) {}
    // 任意整数类型统一转为 64 位整数（避免 int64_t 与 long long 重载歧义）
    template <typename I, std::enable_if_t<std::is_integral_v<I> && !std::is_same_v<I, bool>, int> = 0>
    Value(I v) : type_(Type::Int), i_(static_cast<int64_t>(v)) {}
    Value(double v) : type_(Type::Double), d_(v) {}
    Value(const char* s) : type_(Type::String), s_(s) {}
    Value(std::string s) : type_(Type::String), s_(std::move(s)) {}

    static Value object() { Value v; v.type_ = Type::Object; return v; }
    static Value array() { Value v; v.type_ = Type::Array; return v; }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }
    bool isString() const { return type_ == Type::String; }
    bool isNumber() const { return type_ == Type::Int || type_ == Type::Double; }
    bool isBool() const { return type_ == Type::Bool; }

    // 取值（类型不匹配时返回默认值）
    bool asBool(bool def = false) const { return type_ == Type::Bool ? b_ : def; }
    int64_t asInt(int64_t def = 0) const;
    double asDouble(double def = 0.0) const;
    const std::string& asString() const;
    std::string str(const std::string& def = {}) const {
        return type_ == Type::String ? s_ : def;
    }

    // object 操作
    Value& operator[](const std::string& key);
    const Value& operator[](const std::string& key) const; // 不存在返回静态 null
    bool contains(const std::string& key) const;
    void set(const std::string& key, Value v) { (*this)[key] = std::move(v); }
    const std::map<std::string, Value>& members() const { return obj_; }

    // array 操作
    void push(Value v);
    std::size_t size() const;
    Value& operator[](std::size_t i);
    const Value& operator[](std::size_t i) const;
    const std::vector<Value>& items() const { return arr_; }

    std::string dump(int indent = -1) const;
    static bool parse(const std::string& text, Value& out, std::string* error = nullptr);

private:
    Type type_ = Type::Null;
    bool b_ = false;
    int64_t i_ = 0;
    double d_ = 0.0;
    std::string s_;
    std::vector<Value> arr_;
    std::map<std::string, Value> obj_;

    void dumpTo(std::string& out, int indent, int depth) const;
    static void escapeString(const std::string& s, std::string& out);
};

} // namespace nx::json
