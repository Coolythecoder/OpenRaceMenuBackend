#include "orm/interop/LegacyObjects.h"

#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>

using namespace orm::attachments;
using namespace orm::attachments::legacy;
using ID=std::uint32_t;

struct SKSESerializationInterface {
    std::string data;
    std::size_t offset{};
    ID remap{0xFE123FED};
    std::string_view remaining() const {return std::string_view(data).substr(offset);}
};
class VMValue {
public:
    bool value{true};
};

namespace {
void check(bool value)
{
    if (!value) throw std::runtime_error("SKSE saved mesh contract");
}

struct Bridge {
    struct Source final : Input {
        SKSESerializationInterface* io;
        explicit Source(SKSESerializationInterface* raw):io(raw) {}
        bool read(void* out,ID size) override
        {
            if (io->remaining().size()<size) return false;
            std::memcpy(out,io->remaining().data(),size);
            io->offset+=size;
            return true;
        }
        ID resolve(ID saved) override
        {
            check(saved==0x03000123 || saved==0xFE123FED);
            return io->remap;
        }
    };
    static bool save(SKSESerializationInterface* io,std::string_view data)
    {
        io->data.append(data);
        return true;
    }
    static Queue& queue() {static Queue q;return q;}
    static inline unsigned rejected{},conflicts{};
    static void conflict(ID) noexcept {++conflicts;}
    static inline ID suspended{52};
    static void invalid(const char*,ID) noexcept {++rejected;}
    static inline std::optional<Request> live{};
    static std::optional<Request> arguments(ID,bool,Invocation&) {return live;}
    static inline bool removing{};
    static bool fail(VMValue& value,ID stack,bool detach,Invocation&) noexcept
    {
        if (stack!=suspended || detach!=removing) return false;
        value.value=false;
        return true;
    }
};

struct Registry final : SKSEObjectRegistry {
    std::map<std::string,const ISKSEObjectFactory*> entries;
    void RegisterFactory(ISKSEObjectFactory* factory) override
    {
        check(entries.emplace(factory->ClassName(),factory).second);
    }
    const ISKSEObjectFactory* GetFactoryByName(const char* name) const override
    {
        const auto found=entries.find(name);
        return found==entries.end() ? nullptr : found->second;
    }
    std::unique_ptr<ISKSEDelayFunctor> create(bool detach)
    {
        const auto* factory=GetFactoryByName(detach ? "DetachMeshLatentFunctor" : "AttachMeshLatentFunctor");
        check(factory!=nullptr);
        auto* object=factory->Create();
        auto* functor=dynamic_cast<ISKSEDelayFunctor*>(object);
        check(functor && std::strcmp(object->ClassName(),factory->ClassName())==0);
        return std::unique_ptr<ISKSEDelayFunctor>(functor);
    }
};

std::string word(std::uint64_t value,unsigned count=4)
{
    std::string out;
    for (unsigned n=0;n<count;++n) out.push_back(static_cast<char>(value>>(8*n)));
    return out;
}
std::string text(std::string s) {return word(s.size(),2)+s;}
const auto header=word(52)+word(0x03000123)+word(1,1);
const auto trailer=word(4500,8)+word(10)+word(8);

void exercise(Registry& registry,bool detach)
{
    Bridge::removing=detach;
    auto& queue=Bridge::queue();
    queue.restore({});
    auto data=header;
    if (!detach) data+=text("Armor\\Bow.nif");
    data+=text(detach ? "A" : "Bow");
    if (!detach) data+=word(1,1)+word(2)+text("Rope")+text("Bowstring");
    auto op=registry.create(detach);
    for (std::size_t end=0;end<data.size();++end) {
        SKSESerializationInterface partial{data.substr(0,end)};
        check(!op->Load(&partial,1));
    }
    SKSESerializationInterface io{data+trailer};
    check(!op->Load(&io,99) && !io.offset);
    check(op->Load(&io,1) && io.remaining()==trailer);
    SKSESerializationInterface second{};
    check(op->ClassVersion()==2 && op->Save(&second));
    auto duplicate=registry.create(detach);
    auto other=registry.create(!detach);
    SKSESerializationInterface badKind=second;
    check(!other->Load(&badKind,2));
    auto wrongStack=second;
    wrongStack.data[0]++;
    check(!duplicate->Load(&wrongStack,2));
    second.data+=trailer;
    check(duplicate->Load(&second,2) && second.remaining()==trailer);
    VMValue value{};
    ID stack{};
    std::int32_t delay{};
    op->Run(value);
    op->Run(value);
    duplicate->Run(value);
    check(!op->ShouldReschedule(delay) && !op->ShouldResumeStack(stack));
    check(!duplicate->ShouldResumeStack(stack) && !op->Save(&io));
    const auto jobs=queue.snapshot();
    check(jobs.size()==1 && jobs[0].stack==52 && jobs[0].ref==0xFE123FED && jobs[0].first);
    check(jobs[0].remove==detach && jobs[0].name==(detach ? "A" : "Bow"));
    if (!detach) check(jobs[0].filter==std::vector<std::string>{"Rope","Bowstring"} && jobs[0].replace);

    // A missing master keeps the suspended result and drops the target.
    queue.restore({});
    io={data,0,0};
    check(op->Load(&io,1));
    op->Run(value);
    check(queue.snapshot().size()==1 && queue.snapshot()[0].ref==0);

    auto raw=header+word(0x0000012100010010,8);
    if (!detach) raw+=word(0x0000012300ABF008,8)+word(0,1)+word(5);
    io={raw+trailer};
    check(op->Load(&io,1) && io.remaining()==trailer);
    op->Run(value);
    check(value.value && !op->ShouldResumeStack(stack)); // active queue wins
    queue.restore({});
    io={raw+trailer};
    check(op->Load(&io,1));
    second={};
    check(op->ClassVersion()==evidenceVersion && op->Save(&second));
    check(second.data.size()==16);
    check(!other->Load(&second,evidenceVersion));
    second.offset=0;
    check(duplicate->Load(&second,evidenceVersion));
    duplicate->Run(value);
    check(!value.value && duplicate->ShouldResumeStack(stack) && stack==52);
    check(!duplicate->ShouldResumeStack(stack) && queue.snapshot().empty());
    Bridge::suspended=100;
    value.value=true;
    op->Run(value);
    check(!op->ShouldResumeStack(stack) && value.value);
    Bridge::suspended=52;
    // Only the VM can supply missing text. Require a matching ref, view,
    // operation, replacement flag and filter count after another save.
    const auto expectedFlags=detach ? 3U : 1U;
    check(second.data==word(52)+word(0xFE123FED)+word(expectedFlags)+word(detach ? 0 : 5));
    for (std::size_t n=0;n<second.data.size();++n) {
        SKSESerializationInterface partial{second.data.substr(0,n)};
        check(!registry.create(detach)->Load(&partial,evidenceVersion));
    }
    Request candidate{52,0xFE123FED,true,detach,false,detach ? "" : "armor/test.nif","Sleeve",{}};
    if (!detach) candidate.filter={"one","two","three","four","five"};
    auto recover=[&](Request current,bool accepted) {
        io={second.data+trailer};
        auto copy=registry.create(detach);
        check(copy->Load(&io,evidenceVersion) && io.remaining()==trailer);
        const auto prior=Bridge::conflicts;
        Bridge::live=std::move(current);
        value.value=true;
        copy->Run(value);
        if (accepted) {
            check(!copy->ShouldResumeStack(stack) && queue.snapshot()==List{candidate});
            queue.restore({});
        } else {
            check(!copy->ShouldResumeStack(stack) && value.value && queue.snapshot().empty());
            check(Bridge::conflicts==prior+1);
        }
        Bridge::live.reset();
    };
    recover(candidate,true);
    auto wrong=candidate;wrong.stack=11;recover(wrong,false);
    wrong=candidate;wrong.ref=0x14;recover(wrong,false);
    wrong=candidate;wrong.first=false;recover(wrong,false);
    wrong=candidate;wrong.name.clear();recover(wrong,false);
    wrong=candidate;wrong.remove=!detach;recover(wrong,false);
    if (!detach) {
        wrong=candidate;wrong.replace=true;recover(wrong,false);
        wrong=candidate;wrong.filter.clear();recover(wrong,false);
        wrong=candidate;wrong.path="../bad.nif";recover(wrong,false);
    }
    for (auto fields:{word(8)+word(0),word(expectedFlags)+word(129)}) {
        io={word(52)+word(0x03000123)+fields};
        check(!registry.create(detach)->Load(&io,evidenceVersion));
    }
}

} // namespace

int main()
try {
    Registry registry;
    check(install<Bridge,false>(registry) && install<Bridge,true>(registry));
    check(!install<Bridge,false>(registry) && registry.entries.size()==2);
    exercise(registry,false);
    exercise(registry,true);
    for (const auto& end:{text("..\\bad.nif")+text("x")+word(0,1)+word(0),
            text("x.nif")+text("y")+word(2,1)+word(0),
            text("x.nif")+text("y")+word(1,1)+word(129)}) {
        SKSESerializationInterface io{header+end};
        check(!registry.create(false)->Load(&io,1));
    }
    check(Bridge::rejected>10);
    std::cout<<"SKSE attachment registry, v1 cursors, v2 resave, v3 evidence and frame recovery and duplicate result ownership passed\n";
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
