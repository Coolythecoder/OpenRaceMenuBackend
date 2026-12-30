// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PresetRepair.h"
#include <iostream>
#include <stdexcept>

using namespace orm;
namespace s=orm::selection;
void check(bool test) {if (!test) throw std::runtime_error("Preset dependency policy");}

int main()
try {
    Preset input;
    input.modNames={"Missing.esp","missing.ESP","Available.esm"};
    input.mods.emplace(4,"Missing.esp");
    input.headTexture="Missing.esp|000001";
    input.tints={{1,0xff001122,"Textures/Makeup/Good.dds"},{2,0xff113355,"gone.dds"},{3,0,"old.dds"}};
    Property bad{9,0,2,std::string("GONE.dds")};
    input.extra.overrides={{"Body [Ovl0]",{bad,{8,-1,4,1.0F}}},{"other",{bad}}};
    // A damaged diffuse and its opacity can be in separate rows.
    input.extra.overrides.push_back({"body [ovl0]",{{8,-1,4,0.7F}}});
    input.extra.skin={{1,false,{bad}},{1,false,{{8,-1,4,0.7F}}}};
    input.extra.faceTextures={{2,"gone.dds"},{3,"makeup/good.dds"}};
    input.extra.overlays=true;
    const auto loaded=[](std::string_view name){return name=="Available.esm";};
    unsigned calls{};
    const auto texture=[&](std::string_view path){++calls;return path=="makeup\\good.dds";};
    auto copy=input;
    const auto strict=s::review(copy,s::all,false,loaded,texture);
    check(!strict.allowed && calls==2 && copy.extra==input.extra && copy.tints==input.tints);
    check(strict.issues.size()==6 && strict.issues[0]=="Missing plugin: Missing.esp");
    calls=0;
    const auto cosmetic=s::review(copy,s::nose,false,loaded,texture);
    check(cosmetic.allowed && !calls && cosmetic.issues.size()==1);
    const auto fixed=s::review(copy,s::all,true,loaded,texture);
    check(fixed.allowed && calls==2 && copy.headTexture.empty() && copy.tints.size()==2);
    check(copy.tints[0]==input.tints[0] && copy.tints[1]==input.tints[2]);
    check(copy.extra.overrides.size()==1 && copy.extra.overrides.front().node=="other" &&
        !copy.extra.overlays && copy.extra.skin.empty() && copy.extra.faceTextures.size()==1);
    copy.extra.body["Shape"]={{"Missing.esp",0.4F},{"OBody",0.5F}};
    check(!s::review(copy,s::body,false,loaded,texture).allowed && copy.extra.body.at("Shape").size()==2);
    check(s::review(copy,s::body,true,loaded,texture).allowed && copy.extra.body.at("Shape").size()==1);
    copy.tints[0].texture="../invalid.dds";
    try { (void)s::review(copy,s::tints,true,loaded,texture);return 2; }
    catch (const std::invalid_argument&) {}
    copy.tints.clear();
    for (unsigned i=0;i<129;++i) copy.tints.push_back({i,0xff000000,std::to_string(i)+".dds"});
    try { (void)s::review(copy,s::tints,false,loaded,texture);return 3; }
    catch (const std::invalid_argument&) {}
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
