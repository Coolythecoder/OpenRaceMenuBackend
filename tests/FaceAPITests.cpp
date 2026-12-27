#include "orm/FaceAPI.h"

#include <iostream>
#include <limits>

namespace RE { class TESNPC {public: unsigned id;}; }

int main()
{
    using namespace orm;
    using namespace orm::face;
    std::map<unsigned,MorphValues> bases;
    Provider provider({
        [&](RE::TESNPC& npc) {return bases[npc.id];},
        [&](RE::TESNPC& npc,std::string_view name,float value) {change(bases[npc.id],name,value,true);},
        [&]{bases.clear();}
    });
    interop::FaceMorphs& api = provider;
    RE::TESNPC a{1},b{2};
    interop::FixedString key{"JawWidth"};
    if (api.GetVersion()!=2 || api.GetMorphValueByName(nullptr,key)!=0) return 1;
    api.SetMorphValue(&a,key,0.3F);
    api.SetMorphValue(&b,{"JAWwidth"},-0.4F);
    if (api.GetMorphValueByName(&a,{"jawwidth"})!=0.3F || api.GetMorphValueByName(&b,key)!=-0.4F) return 2;
    api.SetMorphValue(&a,{"JAWwidth"},0);
    api.SetMorphValue(&b,key,std::numeric_limits<float>::infinity());
    api.SetMorphValue(&a,{"bad\nkey"},2);
    api.SetMorphValue(nullptr,key,1);
    if (bases[1].size()!=1 || api.GetMorphValueByName(&b,key)!=-0.4F) return 3;
    MorphValues first{{"Lip",0.1F},{"JawWidth",1.F}};
    auto second = first;
    inherit(first,bases[1]);
    inherit(second,bases[2]);
    if (first.size()!=1 || first.at("Lip")!=0.1F || second.size()!=2 || second.at("JAWwidth")!=-0.4F) return 4;
    if (change(first,std::string(256,'a'),1) || change(first,"",1) || change(first,"X",10001)) return 5;
    if (!change(first,"LIP",0) || !first.empty()) return 6;
    AppearanceData saved;
    saved.custom = bases[1];
    if (parseAppearance(serializeAppearance(saved))!=saved) return 7;
    bases[1]={{"JAWwidth",0.75F},{"JawWidth",-0.5F}};
    if (api.GetMorphValueByName(&a,key)!=-0.5F) {
        std::cerr<<"Native face value differs from the menu\n";
        return 9;
    }
    const auto aliases=serializeAppearance(AppearanceData{.custom=bases[1]});
    if (parseAppearance(aliases).custom!=bases[1] || serializeAppearance(parseAppearance(aliases))!=aliases) return 10;
    MorphValues npc{{"JawWidth",1.0F},{"Lip",0.25F}};
    inherit(npc,bases[1]);
    if (npc!=MorphValues{{"JawWidth",-0.5F},{"Lip",0.25F}}) return 11;
    bases[1]["JawWidth"]=0;
    inherit(npc,bases[1]);
    if (npc!=MorphValues{{"Lip",0.25F}}) return 12;
    api.SetMorphValue(&a,key,0.375F);
    if (bases[1]!=MorphValues{{"JawWidth",0.375F}}) return 13;
    MorphValues full;
    for (unsigned i=0;i<8192;++i) full.emplace("Channel-"+std::to_string(i),0.5F);
    if (change(full,"Extra",1.0F) || !change(full,"CHANNEL-1",1.0F) || full.size()!=8192 ||
        full.contains("Channel-1") || full.at("CHANNEL-1")!=1.F) return 14;
    auto* savedName=&full.begin()->first;
    if (!change(full,*savedName,0.75F) || full.begin()->second!=0.75F) return 15;
    api.Revert();
    if (!bases.empty()) return 8;
    std::cout << "Native FaceMorph v2 and NPC isolation passed\n";
    return 0;
}
