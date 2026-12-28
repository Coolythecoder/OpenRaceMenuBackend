#pragma once

#include "Visuals.h"
#include "orm/OverlayProvider.h"
#include "orm/PaintLoad.h"

namespace orm::plugin::visuals {
bool hasInstallers();
PaintReport restorePlayerPaint(RE::Actor& actor,const AppearanceData& look,bool closing);
}

namespace orm::plugin::visuals::layers {

using Node=RE::NiNode;
using Object=RE::NiAVObject;
using Set=RE::BGSTextureSet;
using Inputs=NodeProperties;

using orm::overlays::Action;
using orm::overlays::Batch;
using orm::overlays::Region;

bool onMain();
std::optional<TexturePaths> skinTextures(RE::Actor* actor,bool first,int region);
PaintReport restorePaint(RE::Actor& actor,const NodeViews& inputs,bool closing);
void sync(RE::Actor& actor,const NodeViews& inputs,bool enabled,bool armor,bool face);
void reapply(Ref ref,const NodeProperties& values,Object* branch=nullptr);
void release(RE::FormID id);
void resetMembership();
void reset(Ref ref,Region region,const char* name,unsigned first,unsigned second,bool diffuse,bool immediate);
void single(Action action,const char* name,const char* path,Ref ref,Shape* source,Node* parent,
    Set* textures=nullptr,bool diffuse=false);
void batch(Ref ref,Node* parent,Object* object,Batch normal,Batch spell,bool relink);
void build(Ref ref,Node* parent,Object* object,unsigned armor,unsigned addon,bool relink);
bool contains(Ref ref,std::string_view name,bool first);
bool marked(Shape* mesh);
void syncAnimated();

}  // namespace orm::plugin::visuals::layers
