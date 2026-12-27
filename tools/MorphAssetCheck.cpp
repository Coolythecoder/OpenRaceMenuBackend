// SPDX-License-Identifier: GPL-3.0-or-later
// Offline deformation checks against user-supplied assets; never loads Skyrim.
#include "obm/Core.h"
#include "obm/Shading.h"
#include "obm/SkinStream.h"
#include "obm/TriBindings.h"
#include <iomanip>
#include <cstring>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

namespace {
obm::Bytes read(const char* path) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input) throw obm::Error("Cannot read input");
    const auto size=input.tellg();
    if(size<0||static_cast<std::uint64_t>(size)>obm::Limits::fileBytes) throw obm::Error("Invalid input size");
    obm::Bytes bytes(static_cast<std::size_t>(size));input.seekg(0);
    if(!bytes.empty()&&!input.read(reinterpret_cast<char*>(bytes.data()),size)) throw obm::Error("Short input read");
    return bytes;
}
void require(bool condition,const char* message) {if(!condition) throw obm::Error(message);}
// A bounded preorder walk supplied by the independent NIF reader. This
// exercises the same route selection as the in-game traversal. Return each
// selected tag's ordinal, never a path supplied by the test program.
void bindings(std::string_view view) {
    std::optional<bool> first;
    if (view=="first") first=true;
    else if (view=="third") first=false;
    else require(view=="unknown","Expected first, third or unknown perspective");
    std::size_t count{};
    require((std::cin>>count) && count>0 && count<=8192,"Invalid object count");
    std::vector<int> parents(count);
    std::map<std::string,std::size_t> ids;
    std::size_t ordinal{};
    obm::TriBindings<int> map;
    for (std::size_t i=0;i<count;++i) {
        int& parent=parents[i];
        unsigned tags{};
        require((std::cin>>parent>>tags) && parent>=-1 && parent<static_cast<int>(i) && tags<=16,
                "Invalid node parent or declaration count");
        if (!tags) continue;
        std::vector<std::string> names(tags);
        std::vector<std::string_view> declarations;
        std::set<std::string> present;
        for (auto& name:names) {
            int available{};
            require((std::cin>>available>>std::setw(1025)>>std::quoted(name)) &&
                (available==0 || available==1) && name.size()<=1024,"Invalid resource entry");
            declarations.emplace_back(name);
            const auto path=obm::normalizeTriPath(name);
            if (available) present.insert(path);
            ids.try_emplace(path,ordinal++);
        }
        map.bind(&parent,declarations,first,[&](const auto& path){return present.contains(path);});
    }
    require((std::cin>>std::ws).eof(),"Unexpected trailing objects");
    for (auto& parent:parents) {
        map.inherit(&parent,parent<0 ? nullptr : &parents[static_cast<std::size_t>(parent)]);
        if (const auto* path=map.resource(&parent)) std::cout<<ids.at(*path)<<'\n';
        else std::cout<<"-1\n";
    }
}
}
int main(int argc,char** argv) {
    const bool coverage=argc>=4 && std::string_view(argv[1])=="--coverage";
    const bool routes=argc==3 && std::string_view(argv[1])=="--bindings";
    if(!routes && !coverage && argc!=6 && argc!=7) {std::cerr<<"Usage: MorphAssetCheck <stream.bin> <descriptor> <vertices> <body.tri> <shape> [triangles.bin]\n";return 2;}
    try {
        if (routes) {bindings(argv[2]);return 0;}
        if (coverage) {
            // Multi-shape armor can contain rigid child shapes excluded
            // from the TRI. Require every declared target exactly once.
            const auto tri=obm::readTri(read(argv[2]));
            require(!tri.shapes.empty(),"No declared TRI targets");
            std::set<const obm::Shape*> seen;
            std::string marks;
            for (int i=3;i<argc;++i) {
                const auto* target=obm::selectShape(tri,argv[i],false);
                if (target) require(seen.insert(target).second,"Duplicate TRI mapping");
                marks+=target ? 'T' : '-';
            }
            require(seen.size()==tri.shapes.size(),"Missing or ambiguous TRI target");
            std::cout<<marks<<'\n';
            return 0;
        }
        const auto baseline=read(argv[1]);
        const auto descriptor=std::stoull(argv[2],nullptr,0),count=std::stoull(argv[3]);
        require(count>0&&count<=65535,"Invalid vertex count");
        const obm::SkinStream stream(descriptor,static_cast<std::uint32_t>(count));
        const auto layout=stream.layout();
        const auto tri=obm::readTri(read(argv[4]));
        const auto* shape=obm::selectShape(tri,argv[5],false);
        require(shape!=nullptr,"No unambiguous TRI shape match");
        require(obm::deform(baseline,layout,*shape,{}).bytes==baseline,"Reset altered baseline");
        // Check every stored index, including empty/inactive/zero-valued morphs.
        std::set<std::string> names;
        for(const auto& [name,deltas]:shape->position) {
            names.insert(name);for(const auto& delta:deltas) require(delta.index<count,"Position index outside mesh");
        }
        for(const auto& [name,deltas]:shape->uv) {
            names.insert(name);for(const auto& delta:deltas) require(delta.index<count,"UV index outside mesh");
        }
        std::size_t changed=0;obm::Values combined;
        for(const auto& name:names) {
            combined[name]=0.1f;
            const auto result=obm::deform(baseline,layout,*shape,{{name,1.0f}});
            require(result.matchedMorphs==1,"Morph was not selected");
            require(result.bytes==obm::deform(baseline,layout,*shape,{{name,1.0f}}).bytes,"Repeat accumulated deformation");
            require(obm::deform(result.bytes,layout,*shape,{}).bytes==result.bytes,"Result has invalid attributes");
            if(result.bytes!=baseline) ++changed;
            for(std::size_t offset=0;offset<baseline.size();++offset) {
                const auto attribute=offset%layout.stride;
                const bool position=attribute>=layout.positionOffset&&attribute<layout.positionOffset+(layout.fullPrecision?12:6);
                const bool uv=layout.hasUV&&attribute>=layout.uvOffset&&attribute<layout.uvOffset+4;
                if(!position&&!uv) require(result.bytes[offset]==baseline[offset],"Non-morph attribute changed");
            }
        }
        require(!names.empty()&&changed>0,"No effective morphs");
        const auto mixture=obm::deform(baseline,layout,*shape,combined);
        require(obm::deform(mixture.bytes,layout,*shape,{}).bytes==mixture.bytes,"Combined result has invalid attributes");
        require(obm::deform(baseline,layout,*shape,{}).bytes==baseline,"Reset did not restore baseline");
        std::size_t shaded{},rebuilt{};
        if(argc==7) {
            auto topology=read(argv[6]);
            require(!topology.empty() && !(topology.size()%6),"Invalid triangle list");
            std::vector<std::uint16_t> indices(topology.size()/2);
            std::memcpy(indices.data(),topology.data(),topology.size());
            const auto normals=(descriptor>>14)&0x3c, tangents=(descriptor>>18)&0x3c;
            const bool hasTangents=(descriptor>>44)&16u;
            auto output=mixture.bytes,repeat=output,neutral=baseline;
            shaded=obm::shade(baseline,output,descriptor,layout.vertices,indices);
            require(shaded==obm::shade(baseline,repeat,descriptor,layout.vertices,indices) && output==repeat,
                    "Shading changed on repeat");
            require(!obm::shade(baseline,neutral,descriptor,layout.vertices,indices) && neutral==baseline,
                    "Shading changed the reset stream");
            auto reconstructed=mixture.bytes;
            rebuilt=stream.rebuild(reconstructed,indices);
            const auto check=reconstructed;
            require(rebuilt==stream.rebuild(reconstructed,indices) && check==reconstructed,
                "Regeneration changed on repeat");
            for(std::size_t i=0;i<output.size();++i) {
                const auto at=i%layout.stride;
                const bool channel=at>=normals && at<normals+4;
                const bool secondary=hasTangents && ((at>=tangents && at<tangents+4) || (at>=12 && at<16));
                if(!channel&&!secondary) require(output[i]==mixture.bytes[i] && reconstructed[i]==mixture.bytes[i],
                    "Shading overwrote unrelated data");
            }
            require(obm::deform(baseline,layout,*shape,{}).bytes==baseline,"Shading altered baseline");
        }
        std::cout<<"PASS shape="<<argv[5]<<" vertices="<<count<<" morphs="<<names.size()
            <<" changed="<<changed<<" shaded="<<shaded<<" rebuilt="<<rebuilt<<"\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
}
