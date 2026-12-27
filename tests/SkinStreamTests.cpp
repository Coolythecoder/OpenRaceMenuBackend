#include "obm/SkinStream.h"
#include "obm/WeightPair.h"
#include "obm/Topology.h"
#include "obm/TopologyCache.h"
#include "obm/PartitionBinding.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace obm;
void expect(bool condition, const char* why)
{
    if (!condition) throw std::runtime_error(why);
}
template<class F>
void reject(F f)
{
    try { f(); } catch (const Error&) { return; }
    throw std::runtime_error("Invalid mesh accepted");
}
constexpr std::uint64_t descriptor(unsigned prefix)
{
    auto word = [prefix](std::uint64_t i) { return i + prefix; };
    return ((prefix ? 0x5BULL : 0x5AULL) << 44) | (word(3) << 28) | (word(2) << 20) |
           (word(1) << 16) | (word(0) << 8) | (prefix ? 0 : 0x40) | word(6);
}
constexpr std::array<std::uint16_t,3> tri{0, 1, 2};
constexpr std::array<Vec3,3> points{{{0,0,0}, {1,0,0}, {0,1,0}}};
constexpr std::array<Vec2,3> uv{{{0,0}, {1,0}, {0,1}}};
float dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
void unit(const Basis& f)
{
    expect(f.valid, "Missing frame");
    for (auto v : {f.normal, f.tangent, f.bitangent})
        expect(std::abs(dot(v,v)-1) < 2.e-4F, "Non-unit direction");
    expect(std::abs(dot(f.normal,f.tangent)) < 2.e-4F &&
           std::abs(dot(f.normal,f.bitangent)) < 2.e-4F &&
           std::abs(dot(f.tangent,f.bitangent)) < 2.e-4F, "Non-orthogonal basis");
}
void write(Bytes& b, std::size_t off, float x, bool full)
{
    if (full) std::memcpy(b.data()+off,&x,4);
    else {
        const auto h = floatToHalf(x);
        std::memcpy(b.data()+off,&h,2);
    }
}
void exercise(unsigned prefix)
{
    const SkinStream stream(descriptor(prefix),3);
    expect(stream.dynamic()==(prefix==0), "Dynamic position detection");
    const auto l=stream.layout();
    expect(l.fullPrecision==(prefix!=2) && l.hasUV && l.uvOffset==(prefix==2 ? 8u : 16u), "Position precision");
    auto source=stream.join(Bytes(stream.packedBytes(),0x88),Bytes(stream.dynamicBytes(),0x88));
    for (std::size_t i=0;i<points.size();++i) {
        const auto start=i*l.stride;
        const auto unitSize=l.fullPrecision ? 4u : 2u;
        write(source,start,points[i].x,l.fullPrecision);
        write(source,start+unitSize,points[i].y,l.fullPrecision);
        write(source,start+2*unitSize,points[i].z,l.fullPrecision);
        write(source,start+l.uvOffset,uv[i].u,false);
        write(source,start+l.uvOffset+2,uv[i].v,false);
    }
    const auto original=source;
    auto parts=stream.split(source);
    expect(stream.join(parts.packed,parts.positions)==source, "Split round trip");
    expect(stream.matchesPacked(source,parts.packed),"Packed stream comparison");
    parts.packed.back()^=0x80;
    expect(!stream.matchesPacked(source,parts.packed),"Late change in final packed vertex");
    parts.packed.back()^=0x80;
    expect(!stream.matchesPacked({},parts.packed) && !stream.matchesPacked(source,{}),"Short stream matched");
    auto out=source;
    expect(stream.rebuild(out,tri)==3, "No packed frames");
    const auto normal=l.uvOffset+4;
    expect(out[normal+2]==255 && out[normal+5]==255 && out[normal+3]==128 && out[normal+7]==128,
        "Normal or tangent ordering");
    auto expected=source;
    write(expected,l.fullPrecision ? 12 : 6,1.F,l.fullPrecision);
    expect(std::equal(out.begin()+3*l.uvOffset/4,out.begin()+l.uvOffset,
                      expected.begin()+3*l.uvOffset/4), "Bitangent X packing");
    for (std::size_t i=0;i<3;++i) {
        const auto at=i*l.stride;
        expect(std::equal(source.begin()+at+normal+8,source.begin()+at+l.stride,out.begin()+at+normal+8),
            "Skin weights or bones changed");
    }
    // XYZ, UVs, skin weights and unrelated fields can change independently.
    auto edit=stream.trackLighting(original,out,{});
    auto live=out, target=original;
    live[0]^=1;target[0]^=1;
    live[l.uvOffset]^=2;target[l.uvOffset]^=2;
    live.back()^=4;target.back()^=4;
    expect(stream.restoreLighting(live,edit)==3 && live==target,"Restore touched unrelated geometry");
    expect(!stream.restoreLighting(live,edit) && live==target,"Repeated lighting restore");
    auto other=out;
    const auto bit=l.fullPrecision ? 12u : 6u;
    other[l.stride+bit]^=0x40;
    target=original;
    std::copy_n(other.begin()+l.stride,l.stride,target.begin()+l.stride);
    live=other;
    expect(stream.restoreLighting(live,edit)==2 && live==target,"Overwrote another provider's tangent frame");
    // Rebase only the foreign frame, even after many consecutive edits.
    auto again=stream.trackLighting(other,out,edit);
    live=out;
    for (unsigned i=0;i<100;++i) again=stream.trackLighting(live,live,again);
    expect(stream.restoreLighting(live,again)==3 && live==target,"Lost a foreign baseline after re-editing");
    auto broken=edit;
    broken.changes.pop_back();
    live=out;
    reject([&] {stream.restoreLighting(live,broken);});
    broken=edit;
    broken.descriptor^=1;
    reject([&] {stream.restoreLighting(live,broken);});
    reject([&] {stream.trackLighting({},out,edit);});
    expect(live==out,"Invalid lighting restore partially committed");
    auto locked=source;
    expect(stream.rebuild(locked,tri,std::array<std::int32_t,1>{1})==2 &&
           std::equal(locked.begin()+l.stride,locked.begin()+2*l.stride,source.begin()+l.stride),
           "Locked normal was overwritten");
    auto mixed=source;
    const auto repeat=out;
    expect(stream.rebuild(out,tri)==3 && repeat==out, "Regeneration drift");
    Shape shape;
    shape.position["Shape"]={{2,{0,0,2}}};
    auto morphed=deform(source,l,shape,{{"Shape",1.F}});
    expect(stream.displacement(source,morphed.bytes)==2, "Bound expansion");
    expect(stream.rebuild(morphed.bytes,tri)==3 && morphed.bytes[normal+1]<16, "Morph normal");
    const auto blended=blendWeight(source,morphed.bytes,l,.5F);
    expect(stream.displacement(source,blended)==1, "Half or full weight interpolation");
    parts=stream.split(morphed.bytes);
    expect(stream.join(parts.packed,parts.positions)==morphed.bytes, "Published frame round trip");
    expect(deform(source,l,shape,{}).bytes==original && source==original, "Reset did not restore authored bytes");
    reject([&] { stream.rebuild(mixed,std::array<std::uint16_t,3>{0,1,3}); });
    reject([&] { stream.rebuild(mixed,tri,std::array<std::int32_t,1>{-1}); });
    expect(mixed==source, "Partial shading after rejected triangle");
    parts.packed.pop_back();
    reject([&] { stream.join(parts.packed,parts.positions); });
    mixed.pop_back();
    reject([&] { stream.split(mixed); });
}
void seamWeights()
{
    using Indices=std::array<std::uint16_t,6>;
    const Indices lowFaces{0,1,2,3,4,5},highFaces{0,1,4,2,3,5};
    const Indices left{0,1,2,0,2,3},right{0,1,1,2,3,3};
    const std::array<Vec2,6> polygon{{{0,0},{2,0},{2,2},{0,2},{-1,1.5F},{-1,0.5F}}};
    for (const auto prefix:{0U,2U,4U}) {
        const SkinStream stream(descriptor(prefix),6);
        const auto layout=stream.layout();
        const auto stride=layout.stride;
        auto sample=[&](const Indices& ids,float delta) {
            Bytes data(6*stride);
            for (std::size_t i=0;i<ids.size();++i) {
                const auto at=i*stride;
                const auto v=ids[i];
                write(data,at,delta+v,layout.fullPrecision);
                write(data,at+layout.uvOffset,polygon[v].u,false);
                write(data,at+layout.uvOffset+2,polygon[v].v,false);
                write(data,at+stream.weightOffset(),1.F,false);
                // Different normal bytes are why the author needs a seam.
                data[at+layout.uvOffset+4]=static_cast<std::uint8_t>(30+i);
            }
            return data;
        };
        auto low=sample(left,0);
        const auto high=sample(right,8);
        const auto process=[&] {return blendPair({stream,low,lowFaces},{stream,high,highFaces},.5F);};
        const auto pair=process();
        expect(pair.match==WeightMatch::seams && pair.vertices==sample(right,4),"Coincident split seam weight pair");
        low[3*stride+stream.weightOffset()+8]=1;
        reject(process);
        low=sample(left,0);
        write(low,3*stride,.5F,layout.fullPrecision);
        reject(process);
        const std::array<std::uint16_t,12> fanA{0,1,2,0,2,3,0,3,4,0,4,5},fanB{1,2,3,1,3,4,1,4,5,1,5,0};
        const auto bottom=sample(lowFaces,0),top=sample(lowFaces,8);
        const auto patch=blendPair({stream,bottom,fanA},{stream,top,fanB},.5F);
        expect(patch.match==WeightMatch::diagonal && patch.vertices==sample(lowFaces,4),"Changed polygon fan");
        auto flipped=fanB;
        std::swap(flipped[0],flipped[2]);
        reject([&]{blendPair({stream,bottom,fanA},{stream,top,flipped},.5F);});
        auto crossed=top;
        for (unsigned i=0;i<4;++i)
            std::swap(crossed[layout.uvOffset+stride+i],crossed[layout.uvOffset+4*stride+i]);
        reject([&]{blendPair({stream,crossed,fanA},{stream,crossed,fanB},.5F);});
        const SkinStream shortStream(descriptor(prefix),3);
        auto three=top;
        three.resize(3*stride);
        bool mismatch=false;
        try { (void)blendPair({shortStream,three,tri},{stream,top,fanB},.5F); }
        catch (const WeightMismatch&) {mismatch=true;}
        expect(mismatch,"Different vertex counts require high-weight fallback");
    }
}

void weightPairs()
{
    constexpr std::array<std::uint16_t,6> faces{0,1,2,0,2,3},rotated{2,3,0,1,2,0},
        flipped{0,2,1,0,2,3},repeated{0,1,2,0,1,2},other{0,1,3,1,2,3},remapped{2,0,3,2,3,1};
    constexpr std::array<Vec2,4> square{{{0,0},{1,0},{1,1},{0,1}}};
    constexpr std::array<unsigned,4> order{2,0,3,1};
    for (unsigned prefix:{0,2,4}) {
        const SkinStream stream(descriptor(prefix),4);
        const auto layout=stream.layout();
        const auto step=layout.fullPrecision ? 4u : 2u;
        Bytes low(layout.stride*4,1),high(layout.stride*4,3),moved(low.size(),5);
        auto vertex=[&](Bytes& data,std::size_t index,unsigned corner,float delta) {
            const auto at=layout.stride*index;
            for (unsigned i=0;i<3;++i) write(data,at+i*step,float(corner+i)+delta,layout.fullPrecision);
            write(data,at+layout.uvOffset,square[corner].u,false);
            write(data,at+layout.uvOffset+2,square[corner].v,false);
        };
        for (unsigned i=0;i<4;++i) {
            vertex(low,i,i,0);
            vertex(moved,order[i],i,0);
            vertex(high,i,i,4);
        }
        const auto before=high;
        auto expected=blendWeight(low,high,layout,0.25F);
        auto pair=[&](auto& a,auto& indices) {
            return blendPair({stream,a,indices},{stream,high,faces},.25F);
        };
        const auto regular=pair(low,faces);
        const auto diagonal=pair(low,other);
        const auto match=pair(moved,remapped);
        expect(regular.match==WeightMatch::indexed && regular.vertices==expected &&
               pair(low,rotated).vertices==expected,"Indexed pair or face order");
        expect(diagonal.match==WeightMatch::diagonal && diagonal.vertices==expected,"Compatible diagonal");
        expect(match.match==WeightMatch::remapped && match.vertices==expected,"UV neighborhood remap");
        auto parts=stream.split(match.vertices);
        expect(high==before && stream.join(parts.packed,parts.positions)==expected,
            "Weight pair changed high input or separate position buffer");
        reject([&]{pair(low,flipped);});
        reject([&]{pair(low,repeated);});
        reject([&]{pair(moved,flipped);});
        const std::array<std::uint16_t,6> outside{0,1,2,0,2,4};
        reject([&]{pair(low,outside);});
        const std::array<std::uint16_t,0> none{};
        reject([&]{pair(low,none);});
        const auto original=low;
        vertex(low,1,0,1);
        reject([&]{pair(low,other);});
        low=original;
        for (unsigned i=0;i<4;++i) {vertex(low,i,0,0);vertex(high,i,0,2);}
        reject([&]{pair(low,other);});
        low.pop_back();
        reject([&]{pair(low,faces);});
    }
    std::array<std::uint8_t,192> data{};
    expect(privatePositions(data.data()+64,data.data(),64),"Unpaired dynamic clone");
    expect(!privatePositions(data.data()+63,data.data(),64) &&
        !privatePositions(data.data(),data.data()+63,64) &&
        !privatePositions(data.data(),data.data(),64) &&
        !privatePositions(data.data(),data.data()+64,0) &&
        !privatePositions(nullptr,data.data(),64),"Unpaired clone overlap or missing positions");
    expect(privatePositions(data.data()+64,data.data(),data.data()+128,64),"Private dynamic buffer");
    for (auto i:{0,1,63,65,127,128})
        expect(!privatePositions(data.data()+i,data.data(),data.data()+128,64),"Shared dynamic buffer");
    expect(!privatePositions(data.data()+64,nullptr,data.data()+128,64),"Missing original");
}

struct WeightAsset {
    SkinStream format;
    Bytes joined;
    std::vector<std::uint16_t> indices;
    WeightMesh mesh() const {return {format,joined,indices};}
};

WeightAsset weightAsset()
{
    auto read=[](void* p,std::size_t n) {
        if (n && !std::cin.read(static_cast<char*>(p),static_cast<std::streamsize>(n)))
            throw std::runtime_error("Short weight stream");
    };
    std::uint64_t desc{};
    std::uint32_t vertices{},faces{};
    read(&desc,8);read(&vertices,4);read(&faces,4);
    expect(faces && faces<=1024*1024,"Invalid weight face count");
    SkinStream stream(desc,vertices);
    Bytes packed(stream.packedBytes()),split(stream.dynamicBytes());
    std::vector<std::uint16_t> indices(faces*3);
    read(packed.data(),packed.size());read(split.data(),split.size());read(indices.data(),indices.size()*2);
    return {stream,stream.join(packed,split),std::move(indices)};
}

int weightAssets()
{
#ifdef _WIN32
    if (_setmode(_fileno(stdin),_O_BINARY)==-1) throw std::runtime_error("Binary input unavailable");
#endif
    while (std::cin.peek()!=std::char_traits<char>::eof()) {
        const auto low=weightAsset(),high=weightAsset();
        try {
            auto result=blendPair(low.mesh(),high.mesh(),.5F);
            const auto& l=high.format.layout();
            const auto xyz=l.fullPrecision ? 12u : 6u;
            for (std::size_t i=0;i<l.vertices;++i) {
                auto at=i*l.stride+xyz;
                expect(!std::memcmp(high.joined.data()+at,result.vertices.data()+at,l.stride-xyz),
                    "Weight update changed a non-position field");
            }
            const auto radius=high.format.displacement(high.joined,result.vertices);
            const auto shaded=high.format.normals() ? high.format.rebuild(result.vertices,high.indices) : 0;
            const auto parts=high.format.split(result.vertices);
            expect(high.format.join(parts.packed,parts.positions)==result.vertices,"Weight split failed");
            std::cout<<static_cast<unsigned>(result.match)<<' '<<radius<<' '<<shaded<<std::endl;
        } catch (const WeightMismatch& e) {
            std::cout<<"kept-high "<<e.what()<<std::endl;
        } catch (const Error& e) {
            std::cout<<"rejected "<<e.what()<<std::endl;
        }
    }
    return 0;
}

int asset(std::uint64_t desc, std::uint32_t count, std::uint32_t triangles)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdin),_O_BINARY)==-1) throw std::runtime_error("Binary input unavailable");
#endif
    expect(triangles && triangles<=1024*1024,"Invalid triangle count");
    SkinStream stream(desc,count);
    Bytes packed(stream.packedBytes()), dynamic(stream.dynamicBytes());
    std::vector<std::uint16_t> indices(triangles*3);
    auto read=[](auto& data) {
        const auto size=static_cast<std::streamsize>(data.size()*sizeof(data[0]));
        if (size && !std::cin.read(reinterpret_cast<char*>(data.data()),size))
            throw std::runtime_error("Short stream");
    };
    read(packed); read(dynamic); read(indices);
    expect(std::cin.peek()==std::char_traits<char>::eof(),"Trailing asset data");
    expect(std::ranges::all_of(indices,[=](auto i){return i<count;}),"Index outside stream");
    const auto baseline=stream.join(packed,dynamic);
    auto original=stream.split(baseline);
    expect(original.packed==packed && original.positions==dynamic,"Stream input changed");
    Shape shape;
    shape.position["Edited"]={{indices.front(),{.125F,-.25F,.125F}}};
    auto result=deform(baseline,stream.layout(),shape,{{"Edited",1.F}});
    expect(result.changedVertices==1 && stream.displacement(baseline,result.bytes)>0,"Position did not move");
    const auto beforeLighting=result.bytes;
    const auto rebuilt=stream.rebuild(result.bytes,indices);
    if (stream.normals()) expect(rebuilt>0,"Missing normals on valid triangles");
    const auto parts=stream.split(result.bytes);
    expect(stream.join(parts.packed,parts.positions)==result.bytes,"Split drift");
    const auto change=stream.trackMorph(baseline,result.bytes);
    auto neutral=stream.restoreMorph(result.bytes,change);
    expect(neutral==baseline,"Restoring tracked NIF fields changed the input");
    const auto boneByte=((desc>>28)&15)*4+(stream.dynamic()?16:0);
    auto outside=result.bytes;
    outside[boneByte]^=0x40;
    neutral[boneByte]^=0x40;
    expect(stream.restoreMorph(outside,change)==neutral,"Reverted an independent bone weight");
    auto repeated=deform(baseline,stream.layout(),shape,{{"Edited",1.F}});
    expect(stream.rebuild(repeated.bytes,indices)==rebuilt && repeated.bytes==result.bytes,"Rebuild drift");
    expect(deform(baseline,stream.layout(),shape,{}).bytes==baseline,"Reset failed");
    if (stream.normals()) {
        const auto edit=stream.trackLighting(baseline,result.bytes,{});
        auto live=result.bytes;
        stream.restoreLighting(live,edit);
        expect(live==beforeLighting,"Lighting restore lost the deformation or retained stale shading");
    }
    const auto stride=(desc&15)*4, skin=((desc>>28)&15)*4;
    for (std::size_t i=0;i<count;++i)
        expect(std::memcmp(packed.data()+i*stride+skin,parts.packed.data()+i*stride+skin,12)==0,
               "Bone data changed");
    std::cout<<rebuilt<<'\n';
    return 0;
}
void bodyBudget()
{
    expect(morphCacheAllowance(100,92,60,58,10)==0,"Exact replacement budget refused");
    expect(morphCacheAllowance(100,92,60,20,10)==38,"Cache missing after a shrinking edit");
    expect(morphCacheAllowance(100,92,60,0,0)==68,"Cleared history still charged");
    expect(morphCacheAllowance(100,92,0,8,0)==0,"Exact initial capture refused");
    reject([]{(void)morphCacheAllowance(100,92,60,59,10);});
    reject([]{(void)morphCacheAllowance(100,92,0,9,0);});
    reject([]{(void)morphCacheAllowance(100,92,93,0,0);});
    reject([]{(void)morphCacheAllowance(100,101,93,0,0);});
    reject([]{(void)morphCacheAllowance(100,92,60,SIZE_MAX,1);});
    reject([]{(void)morphCacheAllowance(100,92,60,1,SIZE_MAX);});
}

void trackedBodyFields()
{
    const auto extended=(0x16FULL<<44)|(11ULL<<36)|(8ULL<<28)|(7ULL<<24)|
        (6ULL<<16)|(5ULL<<12)|(4ULL<<8)|12ULL;
    const SkinStream stream(extended,3);
    Bytes source(stream.packedBytes(),0);
    Shape shape;
    shape.position["Hip"]={{0,{1,0,0}}};
    auto applied=deform(source,stream.layout(),shape,{{"Hip",1.F}}).bytes;
    const auto first=stream.trackMorph(source,applied);
    expect(!first.empty() && first.memory()<source.size(),"Sparse history grew beyond the source");
    // A late color, skin and second UV edit on three vertices.
    auto live=applied;
    live[28]=0xDE;
    live[48+32]=0xAD;
    live[96+20]=0xBE;
    auto expected=source;
    expected[28]=0xDE;
    expected[48+32]=0xAD;
    expected[96+20]=0xBE;
    bool reverted=true;
    const auto neutral=stream.restoreMorph(live,first,&reverted);
    expect(!reverted && neutral==expected && stream.restoreMorph(neutral,first,&reverted)==expected && reverted,
        "Restoring a morph erased another writer's attributes");
    auto follow=deform(neutral,stream.layout(),shape,{{"Hip",.5F}}).bytes;
    expect(follow[28]==0xDE && follow[48+32]==0xAD && follow[96+20]==0xBE,
        "Subsequent body edit overwrote a skin or color change");
    follow[32]=12; // a shape callback also edited a private channel
    const auto second=stream.trackMorph(neutral,follow);
    expect(stream.restoreMorph(follow,second)==expected,"Callback edits were baked into the rest pose");
    auto neighbor=follow;
    neighbor[28]^=1; // color, same vertex as the callback's skin write
    neighbor[40]^=4; // bone indices
    neighbor[44]^=8; // eye data
    neighbor[27]^=2; // unused fourth byte of a normal
    auto independent=expected;
    for (unsigned offset:{28,40,44,27}) independent[offset]=neighbor[offset];
    expect(stream.restoreMorph(neighbor,second)==independent,"Grouped independent callback fields");
    follow[32]=14;
    const auto untouched=follow;
    reject([&]{(void)stream.restoreMorph(follow,second);});
    expect(follow==untouched,"Partially committed a refused update");
    live[0]=0x31;
    reject([&]{(void)stream.restoreMorph(live,first);});
    reject([&]{(void)stream.restoreMorph({},first);});
    reject([&]{(void)stream.trackMorph(source,{});});
    reject([&]{(void)stream.trackMorph({},source);});
    reject([&]{(void)stream.restoreMorph(source,{});});
    // Same byte count, different layout and a different vertex count.
    const SkinStream other((0x4BULL<<44)|(6ULL<<28)|(5ULL<<16)|(4ULL<<8)|9ULL,4);
    expect(other.packedBytes()==source.size(),"Wrong layout fixture");
    reject([&]{(void)other.restoreMorph(source,first);});
    const SkinStream alternate(extended|(0x400ULL<<44),3);
    reject([&]{(void)alternate.restoreMorph(source,first);});
    std::mt19937 rng(0x531du);
    for (const auto desc:std::array<std::uint64_t,5>{descriptor(0),descriptor(2),descriptor(4),extended,
        (0x41ULL<<44)|(4ULL<<28)|7ULL}) {
        const SkinStream variant(desc,13);
        Bytes original(variant.packedBytes()+variant.dynamicBytes());
        for (auto& b:original) b=static_cast<std::uint8_t>(rng());
        auto unchanged=variant.trackMorph(original,original);
        expect(unchanged.empty() && variant.restoreMorph(original,unchanged)==original,"Empty edit");
        for (std::size_t i=0;i<original.size();++i) {
            auto edited=original;
            edited[i]^=0x80;
            const auto history=variant.trackMorph(original,edited);
            expect(variant.restoreMorph(edited,history)==original,"Attribute skipped in tracked layout");
            edited[i]^=0x40;
            reject([&]{(void)variant.restoreMorph(edited,history);});
        }
        for (int pass=0;pass<400;++pass) {
            auto edited=original;
            for (auto& b:edited) if ((rng()&3)==0) b^=static_cast<std::uint8_t>(rng());
            const auto history=variant.trackMorph(original,edited);
            expect(variant.restoreMorph(edited,history)==original,"Multi-attribute drift");
        }
    }
}

void strips()
{
    using List=std::vector<std::uint16_t>;
    const List first{0,1,2,3,4,5,6,7,8};
    const List lengths{5,4};
    const List expected{0,1,2,2,1,3,2,3,4,5,6,7,7,6,8};
    expect(stripTriangles(first,lengths,5,9)==expected,"Strip winding or restart");
    const auto strip=indexRead(18,5,lengths),padded=indexRead(20,5,lengths);
    expect(strip && strip->strips && strip->words==9 && padded && padded->strips,"Strip draw width");
    const auto converted=indexRead(30,5,lengths);
    expect(converted && !converted->strips && converted->words==15,"Triangulated GPU list");
    expect(!indexRead(24,5,lengths) && !indexRead(16,5,lengths) &&
        !indexRead(18,6,lengths) && !indexRead(18,5,List{2,7}),"Accepted inconsistent strip");
    expect(!indexRead(12,2,List{6}),"Ambiguous draw width");
    const List joined{0,1,2,2,3,4,5};
    const List nondegenerate{0,1,2,3,2,4,3,4,5};
    expect(stripTriangles(joined,List{7},3,6)==nondegenerate &&
        stripTriangles(joined,List{7},5,6)==nondegenerate,"Degenerate parity");
    expect(stripTriangles(joined,List{7},4,6).empty() && stripTriangles(joined,List{8},5,6).empty() &&
        stripTriangles(joined,List{6},4,6).empty() && stripTriangles(joined,List{7},3,5).empty() &&
        stripTriangles(joined,List{2,5},3,6).empty(),"Rejected invalid strip layout");
    expect(stripTriangles(List{0,1,65535},List{3},1,65535).empty(),"Unhandled strip-cut index");
    expect(!indexRead(12,0,lengths) && !indexRead(12,65536,lengths) &&
        !indexRead(12,1,List{65535,65535,65535,65535}),"Index budget");
}

void normalWithoutTangents()
{
    // Position(4), UV(1), normal(1), skin(3). Preserve the fourth normal
    // byte because there is no bitangent channel in this layout.
    const SkinStream stream((0x4BULL<<44)|(6ULL<<28)|(5ULL<<16)|(4ULL<<8)|9ULL,3);
    auto before=Bytes(stream.packedBytes(),42);
    auto after=before;
    after[20]=1;
    auto changes=stream.trackLighting(before,after,{});
    before[23]=after[23]=5;
    expect(stream.restoreLighting(after,changes)==1 && before==after,"Foreign normal padding");
}

void paletteTests()
{
    for (const auto prefix:{0u,2u,4u}) {
        const SkinStream layout(descriptor(prefix),3);
        const Bytes first(layout.packedBytes(),12);
        auto second=first, third=first;
        const auto stride=first.size()/3;
        for (std::size_t i=0;i<3;++i) {
            std::fill_n(second.data()+i*stride+stride-12,12,91);
            std::fill_n(third.data()+i*stride+stride-12,12,27);
        }
        PartitionStreams streams(layout);
        reject([&]{streams.add(first,third);});
        reject([&]{streams.project(first);});
        streams.add(first,first);
        streams.add(first,second);
        streams.add(first,third);
        streams.add(first,first);
        streams.add(first,second);
        expect(streams.group(0)==0 && streams.group(3)==0 && streams.group(1)==1 &&
               streams.group(4)==1 && streams.group(2)==2,"Partition palette grouping");
        const auto input=layout.join(first,Bytes(layout.dynamicBytes()));
        expect(streams.matches(0,input,first) && streams.matches(4,input,second) &&
               !streams.matches(1,input,first) && !streams.matches(1,input,{}),"Concurrent palette writes");
        reject([&]{streams.group(5);});
        reject([&]{streams.project({});});
        reject([&]{streams.add(first,{});});
        for (std::size_t i=0;i<stride-12;++i) {
            auto inconsistent=second;
            inconsistent[2*stride+i]^=0x80;
            reject([&]{streams.add(first,inconsistent);});
        }
        auto edited=first;
        std::fill(edited.begin(),edited.end(),33);
        const auto out=streams.project(edited);
        expect(out.size()==2,"Duplicate palette uploads");
        for (std::size_t i=0;i<out[0].size();++i) {
            const bool geometric=(i%stride)<(stride-12);
            expect(out[0][i]==(geometric ? 33 : 91) && out[1][i]==(geometric ? 33 : 27),
                   "Foreign skin palette overwritten");
        }
        expect(streams.project(first)==std::vector<Bytes>{second,third},"Private palette restoration");
        for (std::size_t i=streams.count();i<128;++i) streams.add(first,first);
        reject([&]{streams.add(first,first);});
    }

    // Extra UV, normal padding, color, position W, skin and eye data do
    // not participate in these edits. Exercise all holes in the layout.
    const auto desc=(0x16FULL<<44)|(11ULL<<36)|(8ULL<<28)|(7ULL<<24)|
                    (6ULL<<16)|(5ULL<<12)|(4ULL<<8)|12ULL;
    const SkinStream format(desc,1);
    PartitionStreams separated(format);
    Bytes primary(48,0), privateRow(48,99);
    auto editable=[](std::size_t i) {return i<12 || (i>=16 && i<20) || (i>=24 && i<27);};
    for (std::size_t i=0;i<48;++i) if (editable(i)) privateRow[i]=0;
    separated.add(primary,primary);
    separated.add(primary,privateRow);
    const auto changed=separated.project(Bytes(48,1));
    for (std::size_t i=0;i<48;++i)
        expect(changed[0][i]==(editable(i) ? 1 : 99),"Auxiliary channel changed");
}

void topologyCache()
{
    struct Buffer {
        unsigned references=1;
        bool stable=true;
        void AddRef() {++references;}
        void Release() {--references;}
    } a,b,changed;
    struct Draw {Buffer* indexBuffer;};
    struct Row {
        Draw* buffData;
        std::uint16_t triangles=1,strips{};
        std::uint16_t* stripLengths{};
    };
    struct Skin {
        std::span<Row> partitions;
        unsigned vertexCount=6,numPartitions=2;
    };
    Draw first{&a},second{&b};
    std::uint16_t length=3;
    std::array<Row,2> rows{{{&first},{&second,1,1,&length}}};
    Skin live{rows};
    const auto immutable=[](auto* buffer){return buffer->stable;};
    using Cache=TopologyCache<Buffer>;
    const std::vector<std::uint16_t> indices{0,1,2,3,4,5};
    {
        auto copy=indices;
        auto cache=Cache::capture(live,std::move(copy),immutable);
        expect(cache.matches(live) && cache.indices()==indices && cache.memory()>=indices.size()*2 &&
            a.references==2 && b.references==2,"Immutable draws were not retained");
        auto newRows=rows;
        std::uint16_t moved=length;
        newRows[1].stripLengths=&moved;
        live.partitions=newRows;
        expect(cache.matches(live),"A private clone lost unchanged topology");
        const auto check=[&](auto& field,auto replacement) {
            const auto old=field;
            field=replacement;
            expect(!cache.matches(live),"Reused outdated triangle data");
            field=old;
            expect(cache.matches(live),"A rejected match corrupted the cache");
        };
        check(live.vertexCount,7u);
        check(live.numPartitions,1u);
        check(moved,std::uint16_t{4});
        check(newRows[1].stripLengths,nullptr);
        check(newRows[0].buffData,nullptr);
        check(newRows[0].triangles,std::uint16_t{2});
        check(newRows[1].strips,std::uint16_t{0});
        check(first.indexBuffer,&changed);
        check(second.indexBuffer,nullptr);
        auto replacement=std::move(cache);
        expect(replacement.matches(live),"Moved cache lost ownership");
        live.partitions=rows;
    }
    expect(a.references==1 && b.references==1,"Retained a retired GPU index buffer");
    b.stable=false;
    for (int i=0;i<512;++i) {
        auto copy=indices;
        auto cache=Cache::capture(live,std::move(copy),immutable);
        expect(!cache.matches(live) && !cache.memory() && a.references==1 && b.references==1,
            "Cached a mutable draw or leaked a partial capture");
    }
    b.stable=true;
    expect(!Cache::capture(live,{},immutable).matches(live),"Empty draw cache matched");
    rows[1].stripLengths=nullptr;
    auto copy=indices;
    expect(!Cache::capture(live,std::move(copy),immutable).matches(live) && a.references==1,
        "Cached an incomplete strip draw");
}

void partitionTests()
{
    struct Lock {
        int number;
        std::vector<int>& log;
        void lock() {log.push_back(number);}
        void unlock() {log.push_back(-number);}
    };
    std::vector<int> log;
    Lock renderer{1,log},skin{2,log};
    auto job=[&] {
        expect(log==std::vector<int>{-2,-1},"Renderer or skin lock retained during work");
        return 42;
    };
    expect(outsideSceneLocks(renderer,skin,job)==42,"Work result");
    expect(log==std::vector<int>{-2,-1,1,2},"Lock order");
    log.clear();
    reject([&]{outsideSceneLocks(renderer,skin,[&]{job();throw Error("Cancelled upload");});});
    expect(log==std::vector<int>{-2,-1,1,2},"Lost locks after callback failure");
    struct Buffer {
        std::uint8_t* rawVertexData;
        const void* vertexBuffer;
        const void* rawIndexData{};
        const void* indexBuffer{};
        std::uint64_t vertexDesc=descriptor(4);
    };
    struct Part {
        Buffer* buffData;
        std::uint64_t vertexDesc=descriptor(4);
        std::uint32_t vertices=3,triangles=1;
        std::uint16_t* vertexMap{};
        std::uint16_t* triList{};
        std::uint16_t* stripLengths{};
        const void* bones{};
        const void* weights{};
        const void* bonePalette{};
        std::uint16_t strips{},numBones{},bonesPerVertex{};
    };
    struct Skin {
        std::span<Part> partitions;
        std::uint32_t vertexCount=3,numPartitions=2;
    };
    constexpr std::size_t size=120;
    std::array<std::uint8_t,4*size> bytes{};
    int bufferToken{},otherToken{};
    Buffer a{bytes.data(),&bufferToken}, b{bytes.data()+size,&bufferToken};
    Buffer x{bytes.data()+size*2,&bufferToken}, y{bytes.data()+size*3,&bufferToken};
    std::array<Part,2> initial{{{&a},{&b}}}, copy{{{&x},{&y}}};
    Skin before{initial},after{copy};
    const PartitionBinding original(before),isolated(after);
    isolated.requirePrivate(original,size);
    x.rawVertexData[size-1]=127;
    isolated.verify(after);
    expect(!a.rawVertexData[size-1],"In-place edits leaked to original");
    reject([&]{ original.requirePrivate(original,size); });
    auto change=[&](auto& field,auto replacement) {
        auto saved=field;
        field=replacement;
        reject([&]{isolated.verify(after);});
        field=saved;
        isolated.verify(after);
    };
    change(after.vertexCount,4u);
    change(after.numPartitions,0u);
    change(after.partitions,std::span<Part>(initial));
    change(copy[1].buffData,nullptr);
    change(copy[1].buffData,&a);
    change(copy[1].triangles,2u);
    change(copy[1].vertices,0u);
    change(copy[1].vertexDesc,0ULL);
    std::uint16_t strip=3;
    change(copy[1].vertexMap,&strip);
    change(copy[1].stripLengths,&strip);
    change(copy[1].triList,&strip);
    change(copy[1].strips,std::uint16_t{1});
    change(copy[1].numBones,std::uint16_t{1});
    change(copy[1].bonesPerVertex,std::uint16_t{1});
    change(copy[1].bonePalette,&bufferToken);
    copy[1].strips=1;
    reject([&]{(void)PartitionBinding(after);});
    copy[1].stripLengths=&strip;
    const PartitionBinding stripped(after);
    stripped.verify(after);
    reject([&]{stripped.requirePrivate(original,size);});
    strip=4;
    reject([&]{stripped.verify(after);});
    copy[1].stripLengths=nullptr;
    copy[1].strips=0;
    isolated.verify(after);
    change(y.rawVertexData,b.rawVertexData);
    change(y.vertexBuffer,&otherToken);
    change(y.indexBuffer,&otherToken);
    change(y.vertexDesc,0ULL);
    for(auto* address:{a.rawVertexData,b.rawVertexData+1,x.rawVertexData+size-1}) {
        y.rawVertexData=address;
        reject([&]{PartitionBinding(after).requirePrivate(original,size);});
    }
    y.rawVertexData=x.rawVertexData;
    PartitionBinding(after).requirePrivate(original,size);
    copy[1].buffData=&x;
    PartitionBinding(after).requirePrivate(original,size);
    copy[1].buffData=&b;
    reject([&]{PartitionBinding(after).requirePrivate(original,size);});
    after.numPartitions=129;
    reject([&]{(void)PartitionBinding(after);});
}
} // namespace

int main(int argc, char** argv)
try {
    if (argc==2 && std::string_view(argv[1])=="--weights") return weightAssets();
    strips();
    normalWithoutTangents();
    paletteTests();
    partitionTests();
    topologyCache();
    if (argc==5 && std::string_view(argv[1])=="--stream") {
        const auto count=std::stoull(argv[3]), triangles=std::stoull(argv[4]);
        expect(count<=65535 && triangles<=1048576,"Asset count exceeds limit");
        return asset(std::stoull(argv[2],nullptr,0),static_cast<std::uint32_t>(count),
            static_cast<std::uint32_t>(triangles));
    }
    if (argc!=1) return 2;
    weightPairs();
    seamWeights();
    bodyBudget();
    trackedBodyFields();
    for (const auto prefix : {4u,2u,0u}) exercise(prefix);
    reject([] { SkinStream(descriptor(4)|0x10,3); });
    reject([] { SkinStream(descriptor(2)|(0x400ULL<<44),3); });
    reject([] { SkinStream(descriptor(4)^(1ull<<16),3); });
    reject([] { SkinStream(descriptor(0)&~0x40ULL,3); });
    reject([] { SkinStream(descriptor(4),65536); });
    const auto flat=surfaceBasis(points,uv,tri);
    unit(flat[0]);
    expect(flat[0].tangent.y==1 && flat[0].bitangent.x==1 && flat[0].normal.z==1,"Reference tangent direction");
    auto mirror=uv;
    mirror[1].u=-1;
    auto mirrored=surfaceBasis(points,mirror,tri);
    expect(mirrored[0].bitangent.x==-1 && mirrored[0].tangent.y==1, "UV parity");
    const auto empty=std::array<Vec2,3>{};
    unit(surfaceBasis(points,empty,tri)[1]);
    unit(surfaceBasis(points,{},tri)[2]);
    expect(!surfaceBasis(points,uv,std::array<std::uint16_t,3>{0,0,0})[0].valid,"Zero area");
    std::array<Vec3,6> seam{points[0],points[1],points[2],Vec3{-.0001F,0,0},points[1],Vec3{0,1,1}};
    constexpr std::array<std::uint16_t,6> both{0,1,2,3,4,5};
    auto smoothed=surfaceBasis(seam,{},both);
    expect(std::abs(smoothed[0].normal.y+.38268343F)<.001F &&
           smoothed[0].normal.y==smoothed[3].normal.y, "Seam smoothing");
    expect(surfaceBasis(seam,{},both,false)[0].normal.y==0,"Smoothing disable");
    seam[5]={0,0,1};
    expect(surfaceBasis(seam,{},both)[0].normal.y==0, "Sharp split retained");
    seam[0].x=NAN;
    reject([&] { surfaceBasis(seam,{},both); });
    std::mt19937 rng(0x123AB);
    std::uniform_real_distribution<float> random(-3,3);
    for (unsigned k=0;k<5000;++k) {
        auto p=points;
        auto t=uv;
        for (auto& v:p) v={random(rng),random(rng),random(rng)};
        for (auto& v:t) v={random(rng),random(rng)};
        const auto basis=surfaceBasis(p,t,tri);
        for (const auto& f:basis) unit(f);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
