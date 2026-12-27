// SPDX-License-Identifier: GPL-3.0-or-later
#include "interop/DelayWire.h"
#include <iostream>
#include <map>
#include <memory>
#include <string>

using UInt32=std::uint32_t;
using SInt32=std::int32_t;
class ISKSEObject {
public:
    virtual ~ISKSEObject() {}
    virtual const char* ClassName() const=0;
    virtual UInt32 ClassVersion() const=0;
    virtual bool Save(SKSESerializationInterface*)=0;
    virtual bool Load(SKSESerializationInterface*,UInt32)=0;
};
class ISKSEDelayFunctor: public ISKSEObject {
public:
    virtual ~ISKSEDelayFunctor() {}
    virtual void Run(VMValue&)=0;
    virtual bool ShouldReschedule(SInt32&)=0;
    virtual bool ShouldResumeStack(UInt32&)=0;
};
class ISKSEObjectFactory {
public:
    virtual ~ISKSEObjectFactory() {}
    virtual ISKSEObject* Create() const=0;
    virtual const char* ClassName() const=0;
};
class SKSEObjectRegistry {
    std::map<std::string,std::uintptr_t> entries;
public:
    virtual void RegisterFactory(ISKSEObjectFactory* src) {
        std::uintptr_t table{};
        std::memcpy(&table,src,sizeof(table));
        entries.emplace(src->ClassName(),table);
    }
    virtual const ISKSEObjectFactory* GetFactoryByName(const char* name) const {
        const auto found=entries.find(name);
        return found==entries.end()?nullptr:reinterpret_cast<const ISKSEObjectFactory*>(&found->second);
    }
};
extern "C" __declspec(dllimport) bool installObjects(SKSEObjectRegistry*);
extern "C" __declspec(dllimport) bool checkJob(bool);

static bool exercise(const ISKSEObjectFactory& factory,bool detach,bool missing,bool orphan)
{
    std::unique_ptr<ISKSEObject> obj{factory.Create()};
    auto* functor=dynamic_cast<ISKSEDelayFunctor*>(obj.get());
    if (!functor || std::strcmp(functor->ClassName(),factory.ClassName()) || functor->ClassVersion()!=2) return false;
    SKSESerializationInterface io;
    const unsigned char header[]={52,0,0,0,0x23,0x01,0,3,1};
    if (!io.append(header,sizeof(header))) return false;
    if (orphan) io.bytes[0]=53;
    const unsigned char path[]={8,0,'t','e','s','t','.','n','i','f'};
    const unsigned char name[]={5,0,'D','u','m','m','y'};
    const unsigned char lost[]={0x10,0,0x51,0x12,1,0,0,0};
    const unsigned char options[]={0,0,0,0,0};
    const unsigned char tail[]={12,0,0,0,0,0,0,0,42,0,0,0};
    if (!detach && !(missing ? io.append(lost,sizeof(lost)) : io.append(path,sizeof(path)))) return false;
    if (!(missing ? io.append(lost,sizeof(lost)) : io.append(name,sizeof(name)))) return false;
    if (!detach && !io.append(options,sizeof(options))) return false;
    const auto end=io.size;
    if (!io.append(tail,sizeof(tail)) || !functor->Load(&io,1) || io.cursor!=end) return false;
    SKSESerializationInterface second;
    const auto version=functor->ClassVersion();
    if (version!=(missing ? 3U : 2U) || !functor->Save(&second)) return false;
    std::unique_ptr<ISKSEObject> restored{factory.Create()};
    auto* delay=dynamic_cast<ISKSEDelayFunctor*>(restored.get());
    if (!delay || !delay->Load(&second,version) || second.cursor!=second.size) return false;
    VMValue out;
    delay->Run(out);
    if (!orphan) functor->Run(out);
    SInt32 time{}; UInt32 stack{};
    if (delay->ShouldReschedule(time) || delay->ShouldResumeStack(stack)!=orphan ||
        delay->ShouldResumeStack(stack)) return false;
    if (orphan) return !out.value && stack==53;
    return out.value && !functor->ShouldResumeStack(stack) && checkJob(detach);
}

int main()
{
    SKSEObjectRegistry registry;
    if (!installObjects(&registry) || installObjects(&registry)) return 1;
    for (bool detach:{false,true}) {
        auto* factory=registry.GetFactoryByName(detach ? "DetachMeshLatentFunctor" : "AttachMeshLatentFunctor");
        if (!factory) return 2;
        for (unsigned n=0;n<1250;++n) {
            if (!exercise(*factory,detach,false,false) || !exercise(*factory,detach,true,false)) return 3;
        }
        if (!exercise(*factory,detach,true,true)) return 4;
    }
    std::cout<<"5,000 cross-DLL request pairs, cursor limits, recovery and two rejected calls passed\n";
}
