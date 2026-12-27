// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <nlohmann/json.hpp>

namespace orm::testing {
using Json=nlohmann::json;

// A value copy of an ActionScript object. The pinned frontend supplies
// the original data and processes the result after the C++ callback.
struct Value {
    Json data;
    bool operator==(const Value&) const = default;
    bool IsString() const {return data.is_string();}
    const char* GetString() const {return data.get_ref<const std::string&>().c_str();}
    bool IsBool() const {return data.is_boolean();}
    bool IsUndefined() const {return data.is_null();}
    bool IsNumber() const {return data.is_number();}
    bool IsArray() const {return data.is_array();}
    bool IsObject() const {return data.is_object();}
    bool GetBool() const {return data.get<bool>();}
    double GetNumber() const {return data.get<double>();}
    std::size_t GetArraySize() const {return data.size();}
    bool GetElement(std::uint32_t i,Value* out) const
    {
        if (!IsArray() || i>=data.size()) return false;
        out->data=data.at(i);
        return true;
    }
    bool GetMember(const char* name,Value* out) const
    {
        if (!IsObject() || !data.contains(name)) return false;
        out->data=data.at(name);
        return true;
    }
    bool SetMember(const char* name,const Value& value)
    {
        if (!IsObject() || data.value("reject","")==name) return false;
        data[name]=value.data;
        return true;
    }
};
}  // namespace orm::testing
