#include "orm/MovieContract.h"

#include <set>
#include <stdexcept>
#include <string>

using namespace orm::movie;

int main()
{
    auto require=[](bool ok,std::string_view context) {
        if (!ok) throw std::runtime_error(std::string(context));
    };
    std::set<std::string_view> unique;
    for (const auto& s:signatures) {
        require(unique.insert(s.name).second && lookup(s.name)==&s,s.name);
        const auto classify=[&](std::size_t i) {
            require(i<s.arguments.size(),"Read a trailing argument");
            return s.arguments[i]=='?' ? Value::number : static_cast<Value>(s.arguments[i]);
        };
        require(s.accepts(s.arguments.size(),classify) && s.accepts(s.minimum(),classify),s.name);
        require(s.accepts(s.arguments.size()+1,classify),s.name);
        if (s.minimum()) require(!s.accepts(s.minimum()-1,classify),s.name);
        for (std::size_t i=0;i<s.arguments.size();++i) {
            require(!s.accepts(s.arguments.size(),[&](std::size_t j) {
                return i==j ? Value::invalid : classify(j);
            }),s.name);
            require(s.accepts(s.arguments.size(),[&](std::size_t j) {
                return i==j ? Value::empty : classify(j);
            })==(s.arguments[i]=='?'),s.name);
        }
    }
    require(unique.size()==48 && !lookup("GetHeadParts") && !lookup(""),"Registration set");
    require(lookup("EditorAction") && lookup("EditorAction")->arguments=="so" &&
        lookup("EditorAction")->result==Result::error,"Editor tools contract");
    for (auto method:{"GoToAction","RedoAction","UndoAction"}) require(lookup(method)->result==Result::history,method);
    for (auto method:{"ReadPreset","LoadPreset","SavePreset"}) require(lookup(method)->result==Result::error,method);
    for (auto method:{"SetBrushData","SetCurrentBrush","SetMeshData","BeginPaintMesh"})
        require(lookup(method)->result==Result::success,method);
    for (auto method:{"BeginRotateMesh","BeginPanMesh","SetMeshCameraRadius","DoHoverMesh","ExportHead"})
        require(lookup(method)->result==Result::none,method);
    orm::AppearanceData data;
    data.body["Arms"]={{"Positive",0.75F},{"Negative",-0.25F},{"Marker",0.F}};
    data.body["Marker"]={{"OBody",0.F}};
    data.sculpt["face.tri"].offsets[2]={1,2,3};
    data.custom["Brows"]=0.75F;
    std::size_t count=0;
    visitExtraMorphs(data,[&](std::string_view label,float value,unsigned type,std::size_t index) {
        if (count==0) require(label=="$Brows" && type==2 && !index && value==0.75F,"Custom row");
        if (count==1) require(label=="Arms" && type==3 && !index && value==0.5F,"Body row");
        if (count==2) require(label=="Marker" && type==3 && index==1 && value==0,"Marker row");
        ++count;
    });
    require(count==3,"Unexpected sculpt data in preset preview");
    const auto& dye=*lookup("SetItemDyeColor");
    require(dye.minimum()==3 && dye.used(3)==3 && dye.used(8)==4,"Optional dye color");
    require(!lookup("SetItemDyeColors")->accepts(3,[](std::size_t i) {
        return i==1 ? Value::object : Value::number;
    }),"Array and single color calls cannot alias");
}
