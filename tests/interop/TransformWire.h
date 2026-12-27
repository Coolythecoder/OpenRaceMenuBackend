// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

// A client compiled independently of CommonLib and the backend headers.
// Exercise the x64 ABI, including the two concrete serialization slots.
namespace transform_client {
using Id=std::uint32_t;
using Ref=void*;
struct Position {float x{},y{},z{};};
struct Rotation {float heading{},attitude{},bank{};};
struct Transform {
    float matrix[3][3]{};
    Position offset;
    float scale{1};
};
static_assert(sizeof(Transform)==52 && sizeof(Rotation)==12 && sizeof(Position)==12);
struct String {std::string text;std::size_t hash{};};
using Table=std::unordered_map<Id,std::shared_ptr<String>>;

struct Serialization {
    Id version{4};
    void (*unused[5])(){};
    bool (*write)(Id,Id,const void*,Id){};
    void (*unused2[2])(){};
    bool (*next)(Id*,Id*,Id*){};
    Id (*read)(void*,Id){};
    bool (*handle)(std::uint64_t,std::uint64_t*){};
    bool (*form)(Id,Id*){};
};
static_assert(sizeof(Serialization)==104 && offsetof(Serialization,write)==48 &&
    offsetof(Serialization,next)==72);

struct Visitor {
    virtual bool position(const char*,const char*,Position&)=0;
    virtual bool rotation(const char*,const char*,Rotation&)=0;
    virtual bool scale(const char*,const char*,float)=0;
    virtual bool mode(const char*,const char*,Id)=0;
};

struct Interface {
    virtual ~Interface()=default;
    virtual Id version()=0;
    virtual void revert()=0;
    virtual bool hasPosition(Ref,bool,bool,const char*,const char*)=0;
    virtual bool hasRotation(Ref,bool,bool,const char*,const char*)=0;
    virtual bool hasScale(Ref,bool,bool,const char*,const char*)=0;
    virtual bool hasMode(Ref,bool,bool,const char*,const char*)=0;
    virtual void addPosition(Ref,bool,bool,const char*,const char*,Position&)=0;
    virtual void addRotation(Ref,bool,bool,const char*,const char*,Rotation&)=0;
    virtual void addScale(Ref,bool,bool,const char*,const char*,float)=0;
    virtual void addMode(Ref,bool,bool,const char*,const char*,Id)=0;
    virtual Position getPosition(Ref,bool,bool,const char*,const char*)=0;
    virtual Rotation getRotation(Ref,bool,bool,const char*,const char*)=0;
    virtual float getScale(Ref,bool,bool,const char*,const char*)=0;
    virtual Id getMode(Ref,bool,bool,const char*,const char*)=0;
    virtual bool removePosition(Ref,bool,bool,const char*,const char*)=0;
    virtual bool removeRotation(Ref,bool,bool,const char*,const char*)=0;
    virtual bool removeScale(Ref,bool,bool,const char*,const char*)=0;
    virtual bool removeMode(Ref,bool,bool,const char*,const char*)=0;
    virtual bool remove(Ref,bool,bool,const char*,const char*)=0;
    virtual void clear(Ref)=0;
    virtual bool component(Ref,bool,bool,const char*,const char*,std::uint16_t,Transform*)=0;
    virtual void updateAll(Ref)=0;
    virtual void visit(Ref,bool,bool,Visitor&)=0;
    virtual void update(Ref,bool,bool,const char*)=0;
    virtual void save(Serialization*,Id)=0;
    virtual bool load(Serialization*,Id,const Table&)=0;
};
}  // namespace transform_client
