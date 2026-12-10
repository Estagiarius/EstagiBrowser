/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/JsonLite.hpp"

#include <cctype>
#include <cmath>
#include <stdio.h>
#include <stdlib.h>

namespace estagibrowser {
namespace core {

namespace {

const JsonValue& nullSingleton() {
    static const JsonValue kNull;
    return kNull;
}

const std::string& emptyStringSingleton() {
    static const std::string kEmpty;
    return kEmpty;
}

void appendEscapedString(const std::string& s, std::string& out) {
    static const char* kHex = "0123456789abcdef";
    out.push_back('"');
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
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
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0x0F]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void appendUtf8Codepoint(uint32_t cp, std::string& out) {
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

class Parser {
public:
    explicit Parser(const std::string& src)
        : src_(src), pos_(0), depth_(0) {}

    bool parseRoot(JsonValue& out, std::string& err) {
        skipWs();
        if (!parseValue(out, err)) return false;
        skipWs();
        if (pos_ != src_.size()) {
            err = "trailing characters after JSON value";
            return false;
        }
        return true;
    }

private:
    void skipWs() {
        while (pos_ < src_.size()) {
            char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool parseHex4(uint32_t& code) {
        if (pos_ + 4 > src_.size()) return false;
        code = 0;
        for (int i = 0; i < 4; ++i) {
            char c = src_[pos_++];
            code <<= 4;
            if (c >= '0' && c <= '9') code |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') code |= static_cast<uint32_t>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') code |= static_cast<uint32_t>(10 + c - 'A');
            else return false;
        }
        return true;
    }

    bool parseString(std::string& out, std::string& err) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "expected '\"'";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            unsigned char c = static_cast<unsigned char>(src_[pos_++]);
            if (c == '"') {
                return true;
            }
            if (c < 0x20) {
                err = "unescaped control char in JSON string";
                return false;
            }
            if (c == '\\') {
                if (pos_ >= src_.size()) {
                    err = "unterminated escape in JSON string";
                    return false;
                }
                char esc = src_[pos_++];
                switch (esc) {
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
                        if (!parseHex4(cp)) {
                            err = "invalid \\uXXXX escape";
                            return false;
                        }
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= src_.size() &&
                            src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!parseHex4(low) || low < 0xDC00 || low > 0xDFFF) {
                                err = "invalid UTF-16 surrogate pair";
                                return false;
                            }
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                        }
                        appendUtf8Codepoint(cp, out);
                        break;
                    }
                    default:
                        err = "unknown escape sequence";
                        return false;
                }
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        err = "unterminated string literal";
        return false;
    }

    bool parseNumber(JsonValue& out, std::string& err) {
        size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            err = "invalid JSON number";
            return false;
        }
        if (src_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }
        bool isFloat = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                err = "invalid fraction in JSON number";
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                err = "invalid exponent in JSON number";
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }

        std::string numStr = src_.substr(start, pos_ - start);
        if (isFloat) {
            out = JsonValue(std::strtod(numStr.c_str(), NULL));
        } else {
            long long val = ::strtoll(numStr.c_str(), NULL, 10);
            out = JsonValue(static_cast<int64_t>(val));
        }
        return true;
    }

    bool parseValue(JsonValue& out, std::string& err) {
        if (depth_ >= 32) {
            err = "JSON nesting depth exceeded";
            return false;
        }
        skipWs();
        if (pos_ >= src_.size()) {
            err = "unexpected end of JSON input";
            return false;
        }
        char c = src_[pos_];
        if (c == 'n' && src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out = JsonValue();
            return true;
        }
        if (c == 't' && src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out = JsonValue(true);
            return true;
        }
        if (c == 'f' && src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out = JsonValue(false);
            return true;
        }
        if (c == '"') {
            std::string s;
            if (!parseString(s, err)) return false;
            out = JsonValue(s);
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out, err);
        }
        if (c == '[') {
            ++depth_;
            ++pos_;
            out = JsonValue::makeArray();
            skipWs();
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                --depth_;
                return true;
            }
            while (true) {
                JsonValue elem;
                if (!parseValue(elem, err)) {
                    --depth_;
                    return false;
                }
                out.pushBack(elem);
                skipWs();
                if (pos_ >= src_.size()) {
                    err = "unterminated array";
                    --depth_;
                    return false;
                }
                if (src_[pos_] == ']') {
                    ++pos_;
                    --depth_;
                    return true;
                }
                if (src_[pos_] != ',') {
                    err = "expected ',' or ']'";
                    --depth_;
                    return false;
                }
                ++pos_;
            }
        }
        if (c == '{') {
            ++depth_;
            ++pos_;
            out = JsonValue::makeObject();
            skipWs();
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                --depth_;
                return true;
            }
            while (true) {
                skipWs();
                std::string key;
                if (!parseString(key, err)) {
                    --depth_;
                    return false;
                }
                skipWs();
                if (pos_ >= src_.size() || src_[pos_] != ':') {
                    err = "expected ':' in object";
                    --depth_;
                    return false;
                }
                ++pos_;
                JsonValue val;
                if (!parseValue(val, err)) {
                    --depth_;
                    return false;
                }
                out.set(key, val);
                skipWs();
                if (pos_ >= src_.size()) {
                    err = "unterminated object";
                    --depth_;
                    return false;
                }
                if (src_[pos_] == '}') {
                    ++pos_;
                    --depth_;
                    return true;
                }
                if (src_[pos_] != ',') {
                    err = "expected ',' or '}'";
                    --depth_;
                    return false;
                }
                ++pos_;
            }
        }
        err = "unexpected character in JSON";
        return false;
    }

    const std::string& src_;
    size_t pos_;
    int depth_;
};

} // namespace

JsonValue::JsonValue()
    : type_(TypeNull), boolVal_(false), intVal_(0), doubleVal_(0.0) {}

JsonValue::JsonValue(bool b)
    : type_(TypeBool), boolVal_(b), intVal_(b ? 1 : 0), doubleVal_(b ? 1.0 : 0.0) {}

JsonValue::JsonValue(int i)
    : type_(TypeInt), boolVal_(i != 0), intVal_(i), doubleVal_(static_cast<double>(i)) {}

JsonValue::JsonValue(int64_t i)
    : type_(TypeInt), boolVal_(i != 0), intVal_(i), doubleVal_(static_cast<double>(i)) {}

JsonValue::JsonValue(double d)
    : type_(TypeDouble), boolVal_(d != 0.0), intVal_(static_cast<int64_t>(d)), doubleVal_(d) {}

JsonValue::JsonValue(const char* s)
    : type_(TypeString), boolVal_(false), intVal_(0), doubleVal_(0.0), stringVal_(s ? s : "") {}

JsonValue::JsonValue(const std::string& s)
    : type_(TypeString), boolVal_(false), intVal_(0), doubleVal_(0.0), stringVal_(s) {}

JsonValue JsonValue::makeArray() {
    JsonValue v;
    v.type_ = TypeArray;
    return v;
}

JsonValue JsonValue::makeObject() {
    JsonValue v;
    v.type_ = TypeObject;
    return v;
}

bool JsonValue::asBool(bool def) const {
    if (type_ == TypeBool) return boolVal_;
    if (type_ == TypeInt) return intVal_ != 0;
    return def;
}

int64_t JsonValue::asInt(int64_t def) const {
    if (type_ == TypeInt) return intVal_;
    if (type_ == TypeDouble) return static_cast<int64_t>(doubleVal_);
    if (type_ == TypeBool) return boolVal_ ? 1 : 0;
    return def;
}

double JsonValue::asDouble(double def) const {
    if (type_ == TypeDouble) return doubleVal_;
    if (type_ == TypeInt) return static_cast<double>(intVal_);
    return def;
}

const std::string& JsonValue::asString() const {
    if (type_ == TypeString) return stringVal_;
    return emptyStringSingleton();
}

std::string JsonValue::asString(const std::string& def) const {
    if (type_ == TypeString) return stringVal_;
    return def;
}

JsonValue::Array& JsonValue::asArrayMut() {
    if (type_ != TypeArray) {
        type_ = TypeArray;
        arrayVal_.clear();
    }
    return arrayVal_;
}

JsonValue::Object& JsonValue::asObjectMut() {
    if (type_ != TypeObject) {
        type_ = TypeObject;
        objectVal_.clear();
    }
    return objectVal_;
}

void JsonValue::pushBack(const JsonValue& v) {
    asArrayMut().push_back(v);
}

void JsonValue::set(const std::string& key, const JsonValue& v) {
    asObjectMut()[key] = v;
}

bool JsonValue::has(const std::string& key) const {
    if (type_ != TypeObject) return false;
    return objectVal_.find(key) != objectVal_.end();
}

const JsonValue& JsonValue::get(const std::string& key) const {
    if (type_ != TypeObject) return nullSingleton();
    Object::const_iterator it = objectVal_.find(key);
    if (it == objectVal_.end()) return nullSingleton();
    return it->second;
}

std::string JsonValue::dump() const {
    std::string out;
    out.reserve(128);
    dumpTo(out);
    return out;
}

void JsonValue::dumpTo(std::string& out) const {
    switch (type_) {
        case TypeNull:
            out += "null";
            break;
        case TypeBool:
            out += (boolVal_ ? "true" : "false");
            break;
        case TypeInt: {
            char buf[64];
            ::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(intVal_));
            out += buf;
            break;
        }
        case TypeDouble: {
            char buf[64];
            ::snprintf(buf, sizeof(buf), "%.6g", doubleVal_);
            out += buf;
            break;
        }
        case TypeString:
            appendEscapedString(stringVal_, out);
            break;
        case TypeArray: {
            out.push_back('[');
            for (size_t i = 0; i < arrayVal_.size(); ++i) {
                if (i > 0) out.push_back(',');
                arrayVal_[i].dumpTo(out);
            }
            out.push_back(']');
            break;
        }
        case TypeObject: {
            out.push_back('{');
            bool first = true;
            for (Object::const_iterator it = objectVal_.begin(); it != objectVal_.end(); ++it) {
                if (!first) out.push_back(',');
                first = false;
                appendEscapedString(it->first, out);
                out.push_back(':');
                it->second.dumpTo(out);
            }
            out.push_back('}');
            break;
        }
    }
}

bool JsonValue::parse(const std::string& input, JsonValue& out, std::string* err) {
    Parser p(input);
    std::string localErr;
    if (!p.parseRoot(out, localErr)) {
        if (err) *err = localErr;
        return false;
    }
    return true;
}

} // namespace core
} // namespace estagibrowser
