#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gallimon {

// Objeto JSON. El orden de las claves no se conserva: los catálogos
// guardan las listas ordenadas en arrays.
class Json {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Json() = default;

    static Json null();
    static Json makeBool(bool value);
    static Json makeNumber(double value);
    static Json str(std::string value);
    static Json makeArray();
    static Json makeObject();

    static Json parse(std::string_view text);
    static Json loadFile(const std::string& path);
    std::string dump() const;
    void saveFile(const std::string& path) const;

    Kind kind() const { return kind_; }
    bool isNull() const { return kind_ == Kind::Null; }
    bool isBool() const { return kind_ == Kind::Bool; }
    bool isNumber() const { return kind_ == Kind::Number; }
    bool isString() const { return kind_ == Kind::String; }
    bool isArray() const { return kind_ == Kind::Array; }
    bool isObject() const { return kind_ == Kind::Object; }

    bool boolean() const;
    double number() const;
    const std::string& string() const;
    const std::vector<Json>& array() const;
    std::vector<Json>& array();

    bool contains(std::string_view key) const;
    const Json* find(std::string_view key) const;
    Json& operator[](const std::string& key);
    const Json& at(const std::string& key) const;
    const std::map<std::string, Json>& object() const;

    void push(Json value);

    // Ausente, null o tipo distinto -> nullopt. El número 0 sí se devuelve.
    std::optional<double> optionalNumber(std::string_view key) const;
    std::optional<std::string> optionalString(std::string_view key) const;
    std::optional<bool> optionalBool(std::string_view key) const;

    std::string textOr(std::string_view key, std::string fallback) const;
    double numberOr(std::string_view key, double fallback) const;

private:
    Kind kind_ = Kind::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    std::vector<Json> array_;
    std::map<std::string, Json> object_;
};

}
