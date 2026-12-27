#pragma once

#include "orm/LegacyAttachments.h"

#include <utility>

// SKSE's PapyrusObjects and PapyrusDelayFunctors ABI. CommonLib declares
// the registry but does not define it. The object bases must have their
// global names for the host's cross-module dynamic_cast on Windows.
struct SKSESerializationInterface;
class VMValue;
class ISKSEObject {
public:
    virtual ~ISKSEObject()=default;
    virtual const char* ClassName() const=0;
    virtual std::uint32_t ClassVersion() const=0;
    virtual bool Save(SKSESerializationInterface*)=0;
    virtual bool Load(SKSESerializationInterface*,std::uint32_t)=0;
};

class ISKSEDelayFunctor : public ISKSEObject {
public:
    virtual void Run(VMValue&)=0;
    virtual bool ShouldReschedule(std::int32_t&)=0;
    virtual bool ShouldResumeStack(std::uint32_t&)=0;
};

class ISKSEObjectFactory {
public:
    virtual ~ISKSEObjectFactory()=default;
    virtual ISKSEObject* Create() const=0;
    virtual const char* ClassName() const=0;
};

// Non-owning view. No virtual destructor slot on the registry.
class SKSEObjectRegistry {
public:
    virtual void RegisterFactory(ISKSEObjectFactory*)=0;
    virtual const ISKSEObjectFactory* GetFactoryByName(const char*) const=0;
protected:
    ~SKSEObjectRegistry()=default;
};

namespace orm::attachments::legacy {
template<bool Detach>
constexpr const char* objectName=Detach ? "DetachMeshLatentFunctor" : "AttachMeshLatentFunctor";

template<class Bridge,bool Detach>
class Operation final : public ISKSEDelayFunctor {
public:
    const char* ClassName() const override {return objectName<Detach>;}
    std::uint32_t ClassVersion() const override {return saved_.evidence ? evidenceVersion : currentVersion;}
    bool Save(SKSESerializationInterface* io) override
    try {
        return io && pending_ && Bridge::save(io,write(saved_,Detach));
    } catch (...) {return false;}

    bool Load(SKSESerializationInterface* io,std::uint32_t version) override
    try {
        pending_=resume_=false;
        if (!io) return false;
        typename Bridge::Source source(io);
        saved_=read(source,version,Detach);
        pending_=true;
        return true;
    } catch (...) {
        Bridge::invalid(objectName<Detach>,version);
        return false;
    }

    void Run(VMValue& result) override
    {
        if (!std::exchange(pending_,false)) return;
        Invocation call;
        try {
            if (saved_.evidence && saved_.evidence->ref) {
                // An unreadable frame falls through to ordinary rejection.
                // adopt() still arbitrates duplicates before any false result.
                try {
                    auto current=Bridge::arguments(saved_.stack,Detach,call);
                    if (current) {
                        // A complete but different request can belong to a
                        // reused stack. Its actual owner must finish it.
                        if (!saved_.accepts(*current,Detach)) {
                            Bridge::conflict(saved_.stack);
                            return;
                        }
                        saved_.request=std::move(current);
                    }
                } catch (...) {}
            }
            const auto status=Bridge::queue().adopt(saved_.stack,std::move(saved_.request),call);
            // Only the owner completes a stack. Successfully transferred
            // jobs wait for the VM and skeleton in the ordinary game pump.
            if (status==Queue::Adoption::rejected)
                resume_=Bridge::fail(result,saved_.stack,Detach,call);
        } catch (...) {
            resume_=Bridge::fail(result,saved_.stack,Detach,call);
        }
    }

    bool ShouldReschedule(std::int32_t&) override {return false;}
    bool ShouldResumeStack(std::uint32_t& stack) override
    {
        if (!std::exchange(resume_,false)) return false;
        stack=saved_.stack;
        return true;
    }
private:
    Saved saved_;
    bool pending_{},resume_{};
};

template<class Bridge,bool Detach>
class Factory final : public ISKSEObjectFactory {
public:
    ISKSEObject* Create() const override {return new Operation<Bridge,Detach>;}
    const char* ClassName() const override {return objectName<Detach>;}
};

template<class Bridge,bool Detach>
bool install(SKSEObjectRegistry& registry)
{
    // SKSE retains only the vtable pointer. Never put state in a factory.
    static Factory<Bridge,Detach> factory;
    static_assert(sizeof(factory)==sizeof(void*));
    if (registry.GetFactoryByName(factory.ClassName())) return false;
    registry.RegisterFactory(&factory);
    return registry.GetFactoryByName(factory.ClassName())!=nullptr;
}

} // namespace orm::attachments::legacy
