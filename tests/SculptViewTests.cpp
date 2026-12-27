#include "orm/SculptView.h"
#include "../src/graphics/Deferred.h"
#include "orm/HeadFiles.h"
#include "orm/Face.h"
#include "FaceLayerReplay.h"
#include "PlayerSculpt.h"

#include <d3d11.h>
#include <DirectXTex.h>
#include <DirectXMath.h>
#include <cmath>
#include <wrl/client.h>
#include <algorithm>
#include <filesystem>
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <iostream>
#include <string_view>

// Simulate an injector which only forwards deferred context creation.
// The shader factory must come from the unwrapped WARP context.
bool checkDeferred(ID3D11Device* actual)
{
    using Microsoft::WRL::ComPtr;
    struct Forwarder {
        ID3D11Device* owner;
        int mode{};
        HRESULT CreateDeferredContext(UINT flags,ID3D11DeviceContext** context) const
        {
            if (mode==1) return E_FAIL;
            if (mode==2) return S_OK;
            if (mode==3) {
                owner->GetImmediateContext(context);
                return S_OK;
            }
            return owner->CreateDeferredContext(flags,context);
        }
    } wrapper{actual};
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Device> device;
    using orm::graphics::detail::deferred;
    if (!deferred(wrapper,context,device) || device.Get()!=actual ||
        context->GetType()!=D3D11_DEVICE_CONTEXT_DEFERRED) return false;
    const auto previous=context.Get();
    for (wrapper.mode=1;wrapper.mode<=3;++wrapper.mode) {
        if (deferred(wrapper,context,device) || device.Get()!=actual || context.Get()!=previous) return false;
    }
    return true;
}

int displayTest(ID3D11Device* device,const char* file,unsigned iterations)
{
    using namespace orm::graphics;
    using Microsoft::WRL::ComPtr;
    DirectX::ScratchImage seed;
    const auto path=std::filesystem::path(file);
    if (FAILED(DirectX::LoadFromDDSFile(path.c_str(),DirectX::DDS_FLAGS_NONE,nullptr,seed))) return 41;
    const auto& info=seed.GetMetadata();
    if (info.width!=1024 || info.height!=1024 || info.mipLevels!=1 || info.arraySize!=1 ||
        info.format!=DXGI_FORMAT_R8G8B8A8_UNORM) return 42;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(DirectX::CreateShaderResourceView(device,seed.GetImages(),seed.GetImageCount(),info,&view))) return 43;
    ComPtr<ID3D11Resource> image;
    view->GetResource(&image);
    ComPtr<ID3D11Texture2D> target;
    if (FAILED(image.As(&target))) return 44;
    Texture display;
    display.image=target.Detach();
    display.view=view.Detach();
    display.width=display.height=1024;
    display.format=DXGI_FORMAT_R8G8B8A8_UNORM;
    display.mips=1;
    const auto tinyTexture=upload(device,1,1,std::array{0x12345678U});
    if (copyDisplay(tinyTexture,display.view) || copyDisplay(display,display.view) || copyDisplay(display,nullptr)) return 45;
    for (auto color : {0xffaa2299U,0xff11aabcU}) {
        std::vector<std::uint32_t> frame(1024*1024,color);
        frame.front()=0x11223344;
        frame.back()=0x7788aabb;
        auto tex=upload(device,1024,1024,frame);
        if (!copyDisplay(tex,display.view) || pixels(display)!=frame) return 46;
    }
    using namespace orm::sculpt;
    Surface face;
    face.name="Face"; face.host="f.tri";
    face.morphable=face.primary=true;
    face.points={{-2,0,-2},{2,0,-2},{0,0,2}};
    face.triangles={{0,1,2}};
    for (unsigned i=0;i<5;++i) {
        Settings cfg;
        cfg.width=i==0 ? 768 : i==1 ? 1536 : 512;
        cfg.height=i==0 ? 768 : 640;
        cfg.background={0.25F,0.5F,1.F,1.F};
        cfg.fov=60.F;
        cfg.drawPoint=i==3;
        cfg.drawRadius=i==4;
        Editor editor{cfg};
        if (!editor.add(face)) return 47;
        editor.frame();
        SculptView scene;
        auto rendered=scene.create(device,editor,{},true);
        if (!rendered || rendered.width!=1024 || rendered.height!=1024 || !copyDisplay(rendered,display.view)) return 48;
        const auto initial=pixels(display);
        if (initial.empty() || initial.front()!=0xffff8040 || initial[512*1024+512]==initial.front()) return 49;
        if (!editor.point({float(cfg.width)/2,float(cfg.height)/2}) || !scene.draw(editor) ||
            !copyDisplay(rendered,display.view)) return 61;
        if ((initial!=pixels(display))!=(cfg.drawPoint || cfg.drawRadius)) return 62;
        if (i==1) {
            auto native=scene.create(device,editor,{});
            if (!native || native.width!=cfg.width || native.height!=cfg.height ||
                copyDisplay(native,display.view)) return 63;
        }
    }
    // Reopen with the same engine-owned target. Detect borrowed SRVs
    // that survive destruction as well as stale frames on the next open.
    const auto references=[](void* pointer) {
        auto* object=static_cast<ID3D11ShaderResourceView*>(pointer);
        object->AddRef();
        return object->Release();
    };
    const auto inputRefs=references(tinyTexture.view);
    const auto outputRefs=references(display.view);
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    ComPtr<ID3D11Device> foreignDevice;
    if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &foreignDevice,nullptr,nullptr))) return 68;
    const auto foreign=upload(foreignDevice.Get(),1024,1024,std::vector<std::uint32_t>(1024*1024,0xff123456u));
    if (!foreign || copyDisplay(foreign,display.view)) return 69;
    const auto foreignRefs=references(foreign.view);
    for (unsigned pass=0;pass<iterations;++pass) {
        Settings cfg;
        const auto native=(pass%4)==0;
        cfg.width=native ? 1024 : 512;
        cfg.height=native ? 1024 : 384;
        cfg.background=(pass&1) ? std::array{1.F,0.F,0.F,1.F} : std::array{0.F,1.F,0.F,1.F};
        Editor editor{cfg};
        if (!editor.add(face)) return 64;
        editor.frame();
        {
            SculptView scene;
            std::array<Paint,1> paint{};
            paint[0].diffuse=tinyTexture.view;
            paint[0].tintMap=pass%2 ? tinyTexture.view : foreign.view;
            auto frame=scene.create(device,editor,paint,true);
            if (!frame || !copyDisplay(frame,display.view)) return 65;
            if (references(foreign.view)!=foreignRefs) return 70;
            // A different head with an equal surface count can have a different
            // index stream or a shorter vertex array. It needs its own view.
            if (pass==0) {
                Editor other{cfg};
                auto changed=face;
                changed.triangles[0]={0,2,1};
                if (!other.add(changed)) return 71;
                other.frame();
                if (scene.draw(other) || !scene.draw(editor)) return 72;
                changed.points.push_back({0,0,0});
                other=Editor{cfg};
                if (!other.add(changed)) return 73;
                editor=std::move(other);
                editor.frame();
                if (scene.draw(editor)) return 74;
                if (scene.create(nullptr,editor,{}) || scene.draw(editor)) return 75;
            }
            auto result=pixels(display);
            if (result.empty() || result.front()!=((pass&1) ? 0xff0000ffU : 0xff00ff00U)) return 66;
        }
        context->Flush();
        if (references(tinyTexture.view)!=inputRefs || references(display.view)!=outputRefs) return 67;
    }
    std::cout<<iterations<<" Sculpt create/draw/release cycles with stable texture references and expected pixels.\n";
    return 0;
}

// Exercise the player's selected layer from a validated co-save or a LOOK fixture.
// The live FaceGen geometry contains the offsets before opening Sculpt.
int replay(ID3D11Device* device,const char* nif,std::string_view host,orm::AppearanceData look)
{
    using namespace orm;
    using namespace orm::graphics;
    const auto baseline=look;
    const auto* initial=face::findSculpt(look,host);
    if (!initial || initial->offsets.empty()) return 50;
    const auto count=initial->offsets.size();
    std::ifstream file(nif,std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>{file},{}};
    auto shapes=head::read(bytes);
    if (shapes.size()!=1) return 51;
    auto& shape=shapes.front();
    shape.primary=shape.morphable=true;
    shape.host=host;
    const auto neutral=shape.points;
    std::vector<Vec3> offsets(neutral.size());
    if (!face::addSculpt(offsets,*initial)) return 52;
    if (!face_test::replay(neutral,offsets,1024)) return 76;
    if (!face_test::load(neutral,offsets,1024)) return 77;
    std::cout<<"Dynamic head reset, partial reset, bad length, refresh and expression checks passed.\n";
    std::cout<<"1024 player load checks with fresh, copied and regenerated heads passed.\n";
    std::cout<<"1024 head rebuilds with temporary geometry loss passed.\n";
    for (std::size_t i=0;i<neutral.size();++i) {
        const auto delta=shape.basis.vector(offsets[i]);
        shape.points[i]={neutral[i].x+delta.x,neutral[i].y+delta.y,neutral[i].z+delta.z};
    }
    sculpt::Editor model;
    if (!model.add(std::move(shape),initial)) return 53;
    model.frame();
    const auto publish=[&] {
        auto batch=model.prepare();
        return model.publish(batch,look);
    };
    if (model.pending() || !publish() || look!=baseline) return 54;
    SculptView renderer;
    auto surface=renderer.create(device,model,std::vector<Paint>(1));
    if (!surface) return 55;
    const auto result=pixels(surface);
    if (result.size()!=1024*1024 || !model.clear(0) || !renderer.draw(model)) return 56;
    if (!model.pending() || !publish() || face::findSculpt(look,host)) return 74;
    const auto restored=pixels(surface);
    if (restored.size()!=result.size()) return 57;
    std::size_t changed{};
    for (std::size_t i=0;i<result.size();++i) if (result[i]!=restored[i]) ++changed;
    if (!changed) return 58;
    const auto& clean=model.meshes()[0].surface.points;
    for (std::size_t i=0;i<neutral.size();++i) {
        if (std::abs(clean[i].x-neutral[i].x)>1e-4f || std::abs(clean[i].y-neutral[i].y)>1e-4f ||
            std::abs(clean[i].z-neutral[i].z)>1e-4f) return 59;
    }
    model.goTo(-1);
    if (!renderer.draw(model) || pixels(surface)!=result) return 60;
    if (!model.pending() || !publish() || look!=baseline) return 70;
    for (int i=0;i<64;++i) {
        if (model.redo()!=0) return 71;
        if (!publish() || face::findSculpt(look,host)) return 72;
        model.undo();
        if (!publish() || look!=baseline) return 73;
    }
    // A user can switch presets without replacing the head geometry.
    // No stale clear, gesture or history update can wipe the new copy.
    look.sculpt.clear();
    const auto newer=look;
    if (!model.clear(0) || publish() || look!=newer) return 75;
    std::cout<<"Replayed "<<count<<" offsets on "<<neutral.size()<<" vertices. "
        <<"Clear changed "<<changed<<" pixels. Undo restored every pixel and saved offset.\n";
    return 0;
}

// Pipe a single human head from an archive or loose mesh. No file is created.
// Use the protruding tip on the front (+Y), not the center of the viewport.
int mirrorView(ID3D11Device* device)
{
    using namespace orm;
    using namespace orm::sculpt;
    using namespace orm::graphics;
    _setmode(_fileno(stdin),_O_BINARY);
    const std::string bytes{std::istreambuf_iterator<char>(std::cin),{}};
    auto shapes=head::read(bytes);
    if (shapes.size()!=1 || shapes.front().points.empty()) return 80;
    auto& shape=shapes.front();
    shape.primary=shape.morphable=true;
    shape.host=shape.name+".tri";
    const auto rest=shape.points;
    const auto tip=*std::ranges::max_element(rest,{},&Vec3::y);
    Editor editor;
    if (!editor.add(std::move(shape))) return 81;
    editor.frame();
    const auto& mesh=editor.meshes().front();
    const auto& positions=mesh.surface.points;
    SculptView renderer;
    auto texture=renderer.create(device,editor,std::vector<Paint>(1));
    if (!texture) return 82;
    const auto original=pixels(texture);
    if (original.size()!=1024*1024) return 83;
    std::size_t pairs=0,center=0,fallback=0,renders=0;
    float worst=0;
    for (auto tool:{Tool::inflate,Tool::deflate,Tool::smooth,Tool::move}) {
        const auto id=static_cast<Index>(tool);
        if (!editor.select(id) || !editor.setBrush(id,{1.65F,0.08F,1.F,true})) return 84;
        for (float dx:{-0.75F,0.F,0.75F}) {
            const auto p=editor.camera().project({tip.x+dx,tip.y,tip.z});
            const Point touch{p.x,p.y};
            if (!editor.begin(Gesture::paint,touch)) return 85;
            if (tool==Tool::move && !editor.drag(Gesture::paint,{touch.x+3,touch.y+3})) return 86;
            if (!editor.end(Gesture::paint)) return 87;
            editor.point({0,0});  // exclude the brush outline from pixel comparisons
            const auto delta=[&](std::size_t i) {
                const auto a=positions[i],b=rest[i];
                return Vec3{a.x-b.x,a.y-b.y,a.z-b.z};
            };
            const auto before=pairs;
            for (std::size_t i=0;i<positions.size();++i) {
                if (positions[i]==rest[i] || mesh.seam[i]!=i) continue;
                const auto j=mesh.mirror[i];
                if (j==Mesh::unpaired) {++fallback; continue;}
                if (mesh.mirror[j]!=i) return 88;
                if (i==j) ++center;
                else ++pairs;
                const auto a=mesh.plane.vector(delta(i)),b=delta(j);
                worst=std::max({worst,std::abs(a.x-b.x),std::abs(a.y-b.y),std::abs(a.z-b.z)});
            }
            if (before==pairs || worst>1.e-5F || !renderer.draw(editor) || pixels(texture)==original) return 89;
            if (editor.undo()!=-1 || positions!=rest || !renderer.draw(editor) || pixels(texture)!=original) return 90;
            ++renders;
        }
    }
    std::cout<<mesh.surface.name<<" WARP strokes="<<renders<<" paired vertex changes="<<pairs
             <<" center="<<center<<" fallback="<<fallback<<" max error="<<worst
             <<". Undo restored all vertices and pixels.\n";
    return 0;
}

// Compare the same head with and without three extra SMP collision meshes.
// Pipe the face NIF to stdin. Pass the ground, head and body helper paths
// followed by a shader-bearing extra hairline as a positive control.
int collisionView(ID3D11Device* device,char** paths)
{
    using namespace orm;
    using namespace orm::graphics;
    _setmode(_fileno(stdin),_O_BINARY);
    const std::string bytes{std::istreambuf_iterator<char>(std::cin),{}};
    auto parts=head::read(bytes);
    if (parts.size()!=1) return 91;
    auto& face=parts.front();
    face.primary=face.morphable=true;
    face.host="Face.tri";
    std::vector<sculpt::Surface> extras;
    for (int i=0;i<4;++i) {
        std::ifstream input(paths[i],std::ios::binary);
        const std::string raw{std::istreambuf_iterator<char>(input),{}};
        auto part=head::capture(raw,"",0,{});
        if (!part) return 92;
        part->locked=true;
        extras.push_back(std::move(*part));
    }
    const auto render=[&](int mode) {
        sculpt::Editor editor;
        if (!editor.add(face)) throw std::runtime_error("Missing face");
        for (std::size_t i=0;i<extras.size();++i) {
            if (mode==0 && i!=3) continue;
            if (mode==2 && extras[i].physicsHelper(true,false)) continue;
            if (!editor.add(extras[i])) throw std::runtime_error("Missing extra");
        }
        editor.frame();
        SculptView view;
        auto image=view.create(device,editor,std::vector<Paint>(editor.meshes().size()));
        if (!image || !editor.pick({512,512})) throw std::runtime_error("Missing preview or face hit");
        return pixels(image);
    };
    const auto clean=render(0),unfiltered=render(1),actual=render(2);
    if (clean.size()!=1024*1024 || unfiltered.size()!=clean.size() || actual.size()!=clean.size()) return 93;
    std::size_t before=0,after=0;
    for (std::size_t i=0;i<clean.size();++i) {
        before+=unfiltered[i]!=clean[i];
        after+=actual[i]!=clean[i];
    }
    std::cout<<"SMP helper pixel differences before="<<before<<" after="<<after<<"\n";
    return before>0 && after==0 && !extras.back().shaderlessTemplate ? 0 : 94;
}

// Optional local QA on an installed head. No external artwork ships in tests.
int modelView(ID3D11Device* device,const char* nif,const char* destination)
{
    using namespace orm;
    using namespace orm::graphics;
    namespace fs = std::filesystem;
    std::ifstream file(nif,std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>{file},{}};
    auto shapes = head::read(bytes);
    sculpt::Editor model;
    for (auto& shape : shapes) {
        shape.primary = model.meshes().empty();
        shape.host = shape.name+".tri";
        shape.morphable = true;
        if (!model.add(std::move(shape))) return 21;
    }
    model.frame();
    SculptView renderer;
    auto texture = renderer.create(device,model,std::vector<Paint>(model.meshes().size()));
    if (!texture || !model.pick({512,512})) return 22;
    auto data = pixels(texture);
    if (data.size() != 1024*1024) return 23;
    const auto count = std::ranges::count_if(data,[bg=data[0]](auto pixel){return pixel != bg;});
    std::cout << "Visible head pixels " << count << "\n";
    if (count < 100000 || count > 990000) return 24;
    const sculpt::Point nose{512,512};
    const auto before = model.pick(nose);
    if (!before || !model.select(static_cast<unsigned>(sculpt::Tool::inflate)) ||
        !model.begin(sculpt::Gesture::paint,nose) || !model.end(sculpt::Gesture::paint)) return 28;
    const auto after = model.pick(nose);
    if (!after || after->depth >= before->depth || !renderer.draw(model) || data == pixels(texture)) return 29;
    model.goTo(-1);
    model.point({0,0});
    if (!renderer.draw(model) || data != pixels(texture)) return 30;
    if (destination) {
        fs::path path(destination);
        if (path.extension() != ".png" || fs::exists(path)) return 25;
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 26;
        DirectX::Image image{1024,1024,DXGI_FORMAT_R8G8B8A8_UNORM,4096,4096*1024,
            reinterpret_cast<std::uint8_t*>(data.data())};
        const auto hr = DirectX::SaveToWICFile(image,DirectX::WIC_FLAGS_NONE,
            DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG),path.c_str());
        CoUninitialize();
        if (FAILED(hr)) return 27;
    }
    return 0;
}

// Cross-check the portable camera with DirectXMath. Accumulate consecutive
// gestures in screen coordinates, including diagonal drags and off-screen ends.
bool checkTrackball()
{
    using namespace orm::sculpt;
    using namespace DirectX;
    Settings config;
    config.width=960;
    config.height=640;
    Editor editor(config);
    auto rotation=XMQuaternionIdentity();
    const auto sphere=[](Point p) {
        const float u=(480-p.x)/432;
        const float v=(p.y-320)/288;
        const float h=std::sqrt(std::max(0.F,1-u*u-v*v));
        return XMVector3Normalize(XMVectorSet(u,v,h,0));
    };
    for (unsigned i=0; i<256; ++i) {
        const Point a{float(i*133%960),float(i*373%640)};
        const Point b{float(i*177%1300)-170,float(i*331%868)-144};
        const auto start=sphere(a);
        const auto stop=sphere(b);
        const auto delta=XMVectorSetW(XMVector3Cross(start,stop),XMVectorGetX(XMVector3Dot(start,stop)));
        rotation=XMQuaternionNormalize(XMQuaternionMultiply(rotation,delta));
        if (!editor.begin(Gesture::rotate,a) || !editor.drag(Gesture::rotate,b)) return false;
        editor.end(Gesture::rotate);
        const auto basis=editor.camera().axes();
        for (auto point : {orm::Vec3{1,0,0},orm::Vec3{0,1,0},orm::Vec3{0,0,1}}) {
            const auto expected=XMVector3Rotate(XMVectorSet(-point.x,point.z,-point.y,0),rotation);
            const auto local=basis.inverse(point);
            const auto result=XMVectorSet(local.x,local.z,local.y,0);
            if (!XMVector3NearEqual(expected,result,XMVectorReplicate(0.0001F))) return false;
        }
    }
    return true;
}

int main(int argc,char** argv)
{
    if (!checkTrackball()) return 75;
    using namespace orm;
    using namespace orm::graphics;
    using namespace orm::sculpt;
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        &device,nullptr,&ctx))) return 1;
    if (!checkDeferred(device.Get())) return 76;
    if (argc==3 && std::string_view(argv[1])=="--display") return displayTest(device.Get(),argv[2],64);
    if (argc==3 && std::string_view(argv[1])=="--stress") return displayTest(device.Get(),argv[2],512);
    if (argc>1 && std::string_view(argv[1]).starts_with("--")) try {
        if (argc==2 && std::string_view(argv[1])=="--mirror-stream") return mirrorView(device.Get());
        if (argc==6 && std::string_view(argv[1])=="--smp-stream") return collisionView(device.Get(),argv+2);
        if (argc==4 && std::string_view(argv[1])=="--replay") {
            const std::string json{std::istreambuf_iterator<char>{std::cin},{}};
            return replay(device.Get(),argv[2],argv[3],parseAppearance(json));
        }
        if ((argc==5 || argc==6) && std::string_view(argv[1])=="--cosave") {
            auto player=test_support::playerSculpt(test_support::ReplayInput(argv[2]),argv[3],argc==6 ? argv[5] : "");
            return replay(device.Get(),argv[4],player.host,std::move(player.look));
        }
        throw std::invalid_argument("Expected --cosave file.skse female|male head.nif [host.tri] or --replay head.nif host.tri");
    } catch (const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 78;
    }
    if (argc>1) return modelView(device.Get(),argv[1],argc>2 ? argv[2] : nullptr);
    Surface foreground;
    foreground.name = "Face";
    foreground.host = "F.tri";
    foreground.primary = foreground.morphable = true;
    foreground.points = {{-2,-1,-2},{2,-1,-2},{0,-1,2},{0,-1,0}};
    foreground.triangles = {{0,1,3},{1,2,3},{2,0,3}};
    auto background = foreground;
    background.name = "Hair";
    background.host = "H.tri";
    for (auto& p : background.points) p.y -= 2;
    Editor scene;
    if (!scene.add(foreground) || !scene.add(background)) return 2;
    scene.frame();
    auto red = upload(device.Get(),1,1,std::array{0xff0000ffu});
    auto blue = upload(device.Get(),1,1,std::array{0xffff0000u});
    std::array<Paint,2> inputs{};
    inputs[0].diffuse = red.view;
    inputs[1].diffuse = blue.view;
    SculptView view;
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
    auto result = view.create(device.Get(),scene,inputs);
    if (!result) return 3;
    auto original = pixels(result);
    const auto colorAt = [&](const auto& bytes, unsigned x,unsigned y) {return bytes.at(y*1024+x);};
    if (original.size() != 1024*1024 || (colorAt(original,512,512)&255) < 150 ||
        (colorAt(original,512,512)&0xff0000) || scene.pick({512,512})->mesh != 0) return 4;
    scene.configure(0,false,false,false,0);
    if (!view.draw(scene) || !scene.pick({512,512}) || scene.pick({512,512})->mesh != 1) return 5;
    auto second = pixels(result);
    if ((colorAt(second,512,512)&0xff0000) < 0x960000 || colorAt(second,512,512)&255) return 6;
    scene.configure(0,true,false,true,0xff00ff00);
    if (!view.draw(scene)) return 7;
    auto wire = pixels(result);
    if (std::ranges::count_if(wire,[](auto c) {return (c&0xff00)>0xa000;}) < 1000) return 8;
    scene.configure(0,true,false,false,0xffffffff);
    if (!scene.point({512,512}) || !view.draw(scene) || pixels(result) == original) return 9;
    scene.select(0);
    scene.begin(Gesture::paint,{512,512});
    if (!scene.end(Gesture::paint)) return 10;
    scene.point({0,0});
    if (!view.draw(scene)) return 11;
    const auto masked = pixels(result);
    if ((colorAt(masked,512,512)&0xff0000) < 0x400000) return 12;
    scene.goTo(-1);
    if (!view.draw(scene) || pixels(result) != original) return 13;
    scene.begin(Gesture::pan,{512,512});
    scene.drag(Gesture::pan,{850,500});
    scene.end(Gesture::pan);
    scene.begin(Gesture::rotate,{512,512});
    scene.drag(Gesture::rotate,{580,547});
    scene.end(Gesture::rotate);
    if (!view.draw(scene)) return 14;
    const auto shifted = pixels(result);
    for (unsigned y=20; y<1024; y+=41) for (unsigned x=20; x<1024; x+=41) {
        const auto hit = scene.pick({float(x)+0.5F,float(y)+0.5F});
        const auto rgba = colorAt(shifted,x,y);
        const bool correct = hit ? (hit->mesh == 0 ? (rgba&255)>130 : (rgba&0xff0000)>0x820000) :
            rgba == shifted[0];
        if (!correct) {
            std::cerr << "Picking and rendering disagree at " << x << ", " << y << '\n';
            return 15;
        }
    }
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    ctx->IAGetPrimitiveTopology(&topology);
    if (topology != D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP) return 16;
    return 0;
}
