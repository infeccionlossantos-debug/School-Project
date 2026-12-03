#include "json/Json.hpp"

#include "text/Text.hpp"

#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace gallimon {
namespace {

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Json parse() {
        skipBom();
        skipWs();
        Json value = parseValue();
        skipWs();
        if (i_ != text_.size()) {
            fail(tr("sobra texto tras el valor", "extra text after the value"));
        }
        return value;
    }

private:
    std::string_view text_;
    std::size_t i_ = 0;

    [[noreturn]] void fail(const std::string& message) const {
        throw std::runtime_error(std::string(tr("JSON en ", "JSON at ")) + std::to_string(i_) + ": " + message);
    }

    void skipBom() {
        if (text_.size() >= 3 &&
            static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB &&
            static_cast<unsigned char>(text_[2]) == 0xBF) {
            i_ = 3;
        }
    }

    void skipWs() {
        while (i_ < text_.size()) {
            const char c = text_[i_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++i_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (i_ >= text_.size()) {
            fail(tr("entrada cortada", "input ended early"));
        }
        return text_[i_];
    }

    char get() {
        const char c = peek();
        ++i_;
        return c;
    }

    Json parseValue() {
        const char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return Json::str(parseString());
        if (c == 't') return parseLiteral("true", Json::makeBool(true));
        if (c == 'f') return parseLiteral("false", Json::makeBool(false));
        if (c == 'n') return parseLiteral("null", Json::null());
        if (c == '-' || (c >= '0' && c <= '9')) return Json::makeNumber(parseNumber());
        fail(tr("valor no reconocido", "unrecognized value"));
    }

    Json parseLiteral(std::string_view word, Json value) {
        if (text_.substr(i_, word.size()) != word) {
            fail(tr("literal inválido", "invalid literal"));
        }
        i_ += word.size();
        return value;
    }

    Json parseObject() {
        get();
        Json obj = Json::makeObject();
        skipWs();
        if (peek() == '}') {
            get();
            return obj;
        }
        while (true) {
            skipWs();
            if (peek() != '"') fail(tr("se esperaba una clave", "a key was expected"));
            const std::string key = parseString();
            skipWs();
            if (get() != ':') fail(tr("se esperaba ':'", "':' was expected"));
            skipWs();
            obj[key] = parseValue();
            skipWs();
            const char c = get();
            if (c == '}') break;
            if (c != ',') fail(tr("se esperaba ',' o '}'", "',' or '}' was expected"));
        }
        return obj;
    }

    Json parseArray() {
        get();
        Json arr = Json::makeArray();
        skipWs();
        if (peek() == ']') {
            get();
            return arr;
        }
        while (true) {
            skipWs();
            arr.push(parseValue());
            skipWs();
            const char c = get();
            if (c == ']') break;
            if (c != ',') fail(tr("se esperaba ',' o ']'", "',' or ']' was expected"));
        }
        return arr;
    }

    void appendUtf8(std::string& out, unsigned code) const {
        if (code <= 0x7F) {
            out.push_back(static_cast<char>(code));
        } else if (code <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else if (code <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (code >> 18)));
            out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        }
    }

    std::string parseString() {
        if (get() != '"') fail(tr("se esperaba comilla", "a quote was expected"));
        std::string out;
        while (true) {
            if (i_ >= text_.size()) fail(tr("cadena sin cerrar", "unclosed string"));
            const char c = get();
            if (c == '"') break;
            if (c == '\\') {
                if (i_ >= text_.size()) fail(tr("escape cortado", "cut-off escape"));
                const char e = get();
                switch (e) {
                case '"':
                case '\\':
                case '/': out.push_back(e); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    const unsigned unit = parseHex4();
                    if (unit >= 0xD800 && unit <= 0xDBFF) {
                        if (i_ + 1 < text_.size() && text_[i_] == '\\' && text_[i_ + 1] == 'u') {
                            i_ += 2;
                            const unsigned low = parseHex4();
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                const unsigned code = 0x10000 + (((unit - 0xD800) << 10) | (low - 0xDC00));
                                appendUtf8(out, code);
                                break;
                            }
                        }
                    }
                    appendUtf8(out, unit);
                    break;
                }
                default: fail(tr("escape inválido", "invalid escape"));
                }
            } else if (static_cast<unsigned char>(c) < 0x20) {
                fail(tr("control sin escapar", "unescaped control character"));
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    unsigned parseHex4() {
        unsigned value = 0;
        for (int n = 0; n < 4; ++n) {
            if (i_ >= text_.size()) fail(tr("\\u cortado", "cut-off \\u"));
            const char c = get();
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned>(c - 'A' + 10);
            else fail(tr("hex inválido", "invalid hex"));
        }
        return value;
    }

    double parseNumber() {
        const std::size_t begin = i_;
        if (peek() == '-') get();
        if (peek() == '0') {
            get();
        } else if (peek() >= '1' && peek() <= '9') {
            while (i_ < text_.size() && text_[i_] >= '0' && text_[i_] <= '9') ++i_;
        } else {
            fail(tr("número inválido", "invalid number"));
        }
        if (i_ < text_.size() && text_[i_] == '.') {
            ++i_;
            if (i_ >= text_.size() || text_[i_] < '0' || text_[i_] > '9') fail(tr("decimal inválido", "invalid decimal"));
            while (i_ < text_.size() && text_[i_] >= '0' && text_[i_] <= '9') ++i_;
        }
        if (i_ < text_.size() && (text_[i_] == 'e' || text_[i_] == 'E')) {
            ++i_;
            if (i_ < text_.size() && (text_[i_] == '+' || text_[i_] == '-')) ++i_;
            if (i_ >= text_.size() || text_[i_] < '0' || text_[i_] > '9') fail(tr("exponente inválido", "invalid exponent"));
            while (i_ < text_.size() && text_[i_] >= '0' && text_[i_] <= '9') ++i_;
        }
        const std::string slice(text_.substr(begin, i_ - begin));
        // El punto decimal es siempre '.'. No depende del locale de Windows.
        std::size_t p = 0;
        double sign = 1;
        if (slice[p] == '-') {
            sign = -1;
            ++p;
        }
        double value = 0;
        while (p < slice.size() && slice[p] >= '0' && slice[p] <= '9') {
            value = value * 10.0 + static_cast<double>(slice[p] - '0');
            ++p;
        }
        if (p < slice.size() && slice[p] == '.') {
            ++p;
            double place = 0.1;
            while (p < slice.size() && slice[p] >= '0' && slice[p] <= '9') {
                value += static_cast<double>(slice[p] - '0') * place;
                place *= 0.1;
                ++p;
            }
        }
        if (p < slice.size() && (slice[p] == 'e' || slice[p] == 'E')) {
            ++p;
            double expSign = 1;
            if (p < slice.size() && (slice[p] == '+' || slice[p] == '-')) {
                if (slice[p] == '-') expSign = -1;
                ++p;
            }
            int exp = 0;
            while (p < slice.size() && slice[p] >= '0' && slice[p] <= '9') {
                exp = exp * 10 + (slice[p] - '0');
                ++p;
            }
            value *= std::pow(10.0, expSign * exp);
        }
        value *= sign;
        if (p != slice.size() || !std::isfinite(value)) fail(tr("número no representable", "number cannot be represented"));
        return value;
    }
};

}  // namespace

Json Json::null() { return Json(); }

Json Json::makeBool(bool value) {
    Json json;
    json.kind_ = Kind::Bool;
    json.bool_ = value;
    return json;
}

Json Json::makeNumber(double value) {
    Json json;
    json.kind_ = Kind::Number;
    json.number_ = value;
    return json;
}

Json Json::str(std::string value) {
    Json json;
    json.kind_ = Kind::String;
    json.string_ = std::move(value);
    return json;
}

Json Json::makeArray() {
    Json json;
    json.kind_ = Kind::Array;
    return json;
}

Json Json::makeObject() {
    Json json;
    json.kind_ = Kind::Object;
    return json;
}

bool Json::boolean() const {
    if (kind_ != Kind::Bool) throw std::runtime_error("JSON: se esperaba bool");
    return bool_;
}

double Json::number() const {
    if (kind_ != Kind::Number) throw std::runtime_error("JSON: se esperaba número");
    return number_;
}

const std::string& Json::string() const {
    if (kind_ != Kind::String) throw std::runtime_error("JSON: se esperaba cadena");
    return string_;
}

const std::vector<Json>& Json::array() const {
    if (kind_ != Kind::Array) throw std::runtime_error("JSON: se esperaba array");
    return array_;
}

std::vector<Json>& Json::array() {
    if (kind_ != Kind::Array) throw std::runtime_error("JSON: se esperaba array");
    return array_;
}

bool Json::contains(std::string_view key) const {
    return find(key) != nullptr;
}

const Json* Json::find(std::string_view key) const {
    if (kind_ != Kind::Object) return nullptr;
    const auto it = object_.find(std::string(key));
    if (it == object_.end()) return nullptr;
    return &it->second;
}

Json& Json::operator[](const std::string& key) {
    if (kind_ != Kind::Object) {
        kind_ = Kind::Object;
        object_.clear();
    }
    return object_[key];
}

const Json& Json::at(const std::string& key) const {
    const Json* value = find(key);
    if (!value) throw std::runtime_error("JSON: falta la clave " + key);
    return *value;
}

const std::map<std::string, Json>& Json::object() const {
    if (kind_ != Kind::Object) throw std::runtime_error("JSON: se esperaba objeto");
    return object_;
}

void Json::push(Json value) {
    if (kind_ != Kind::Array) throw std::runtime_error("JSON: push sobre un no-array");
    array_.push_back(std::move(value));
}

std::optional<double> Json::optionalNumber(std::string_view key) const {
    const Json* value = find(key);
    if (!value || !value->isNumber()) return std::nullopt;
    return value->number_;
}

std::optional<std::string> Json::optionalString(std::string_view key) const {
    const Json* value = find(key);
    if (!value || !value->isString()) return std::nullopt;
    return value->string_;
}

std::optional<bool> Json::optionalBool(std::string_view key) const {
    const Json* value = find(key);
    if (!value || !value->isBool()) return std::nullopt;
    return value->bool_;
}

std::string Json::textOr(std::string_view key, std::string fallback) const {
    if (auto value = optionalString(key)) return *value;
    return fallback;
}

double Json::numberOr(std::string_view key, double fallback) const {
    if (auto value = optionalNumber(key)) return *value;
    return fallback;
}

Json Json::parse(std::string_view text) {
    return Parser(text).parse();
}

Json Json::loadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error(std::string(tr("No se pudo leer ", "Could not read ")) + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    try {
        return parse(buffer.str());
    } catch (const std::exception& ex) {
        throw std::runtime_error(path + ": " + ex.what());
    }
}

namespace {

void writeString(std::ostream& out, const std::string& text) {
    out << '"';
    for (unsigned char c : text) {
        switch (c) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (c < 0x20) {
                constexpr char hex[] = "0123456789abcdef";
                out << "\\u00" << hex[c >> 4] << hex[c & 0xF];
            } else {
                out << static_cast<char>(c);
            }
        }
    }
    out << '"';
}

void writeNumber(std::ostream& out, double value) {
    if (!std::isfinite(value)) throw std::runtime_error(tr("JSON no admite NaN ni infinito", "JSON does not allow NaN or infinity"));
    const double rounded = std::round(value);
    if (std::abs(value - rounded) < 1e-9 && std::abs(value) < 1e15) {
        out << static_cast<long long>(rounded);
        return;
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss.precision(15);
    oss << value;
    out << oss.str();
}

void writeJson(std::ostream& out, const Json& value) {
    switch (value.kind()) {
    case Json::Kind::Null: out << "null"; break;
    case Json::Kind::Bool: out << (value.boolean() ? "true" : "false"); break;
    case Json::Kind::Number: writeNumber(out, value.number()); break;
    case Json::Kind::String: writeString(out, value.string()); break;
    case Json::Kind::Array: {
        out << '[';
        const auto& items = value.array();
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i) out << ',';
            writeJson(out, items[i]);
        }
        out << ']';
        break;
    }
    case Json::Kind::Object: {
        out << '{';
        bool first = true;
        for (const auto& [key, child] : value.object()) {
            if (!first) out << ',';
            first = false;
            writeString(out, key);
            out << ':';
            writeJson(out, child);
        }
        out << '}';
        break;
    }
    }
}

}  // namespace

std::string Json::dump() const {
    std::ostringstream out;
    writeJson(out, *this);
    return out.str();
}

void Json::saveFile(const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error(std::string(tr("No se pudo escribir ", "Could not write ")) + path);
    out << dump();
    if (!out) throw std::runtime_error(std::string(tr("No se pudo escribir ", "Could not write ")) + path);
}

}  // namespace gallimon
