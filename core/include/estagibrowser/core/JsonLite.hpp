/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_JSONLITE_HPP
#define ESTAGIBROWSER_CORE_JSONLITE_HPP

#include <stdint.h>
#include <map>
#include <string>
#include <vector>

namespace estagibrowser {
namespace core {

class JsonValue {
public:
    enum Type {
        TypeNull = 0,
        TypeBool = 1,
        TypeInt = 2,
        TypeDouble = 3,
        TypeString = 4,
        TypeArray = 5,
        TypeObject = 6
    };

    typedef std::vector<JsonValue> Array;
    typedef std::map<std::string, JsonValue> Object;

    JsonValue();
    explicit JsonValue(bool b);
    explicit JsonValue(int i);
    explicit JsonValue(int64_t i);
    explicit JsonValue(double d);
    explicit JsonValue(const char* s);
    explicit JsonValue(const std::string& s);

    static JsonValue makeArray();
    static JsonValue makeObject();

    Type type() const { return type_; }
    bool isNull() const { return type_ == TypeNull; }
    bool isBool() const { return type_ == TypeBool; }
    bool isNumber() const { return type_ == TypeInt || type_ == TypeDouble; }
    bool isString() const { return type_ == TypeString; }
    bool isArray() const { return type_ == TypeArray; }
    bool isObject() const { return type_ == TypeObject; }

    bool asBool(bool def = false) const;
    int64_t asInt(int64_t def = 0) const;
    double asDouble(double def = 0.0) const;
    const std::string& asString() const;
    std::string asString(const std::string& def) const;
    const Array& asArray() const { return arrayVal_; }
    Array& asArrayMut();
    const Object& asObject() const { return objectVal_; }
    Object& asObjectMut();

    void pushBack(const JsonValue& v);
    void set(const std::string& key, const JsonValue& v);
    bool has(const std::string& key) const;
    const JsonValue& get(const std::string& key) const;

    std::string dump() const;
    static bool parse(const std::string& input, JsonValue& out, std::string* err = NULL);

private:
    void dumpTo(std::string& out) const;

    Type type_;
    bool boolVal_;
    int64_t intVal_;
    double doubleVal_;
    std::string stringVal_;
    Array arrayVal_;
    Object objectVal_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_JSONLITE_HPP
