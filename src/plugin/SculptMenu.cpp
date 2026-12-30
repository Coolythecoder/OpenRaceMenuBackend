#include "GameQueue.h"
#include "SculptMenu.h"
#include "EditorDocuments.h"
#include "EditorEntry.h"
#include "Configuration.h"
#include "HeadCapture.h"
#include "State.h"
#include "Presets.h"
#include "orm/HeadFiles.h"
#include "orm/PresetFiles.h"
#include "orm/SculptPanel.h"
#include "orm/Text.h"
#include <ExternalTexture.h>
#include <TextureRegistration.h>

#include <atomic>
#include <cmath>
#include <limits>
#include <memory>

namespace orm::plugin {
namespace {

using namespace sculpt;
using Value = RE::GFxValue;

std::optional<Index> index(const Value& v)
{
    return v.IsNumber() ? unsignedId(v.GetNumber()) : std::nullopt;
}

float number(const Value& v)
{
    constexpr auto bad = std::numeric_limits<float>::quiet_NaN();
    if (!v.IsNumber()) return bad;
    const auto n = v.GetNumber();
    return std::isfinite(n) && std::abs(n) < 1.e8 ? static_cast<float>(n) : bad;
}

Value field(const Value& v,const char* key)
{
    Value value;
    if (v.IsObject()) v.GetMember(key,&value);
    return value;
}

bool flag(const Value& v,const char* key,bool fallback)
{
    auto prop = field(v,key);
    if (prop.IsBool()) return prop.GetBool();
    if (prop.IsNumber() && std::isfinite(prop.GetNumber())) return prop.GetNumber() != 0;
    return fallback;
}

Point pointer(const Params& p)
{
    const Point pt{number(p.args[0]),number(p.args[1])};
    return {std::trunc(pt.x),std::trunc(pt.y)};
}

struct Display {
    editor::library::Confirmation projectPrompt;
    std::uintptr_t movie{};
    HeadCapture head;
    graphics::SculptView view;
    graphics::Texture output;
    TexturePtr texture;
    RE::BSFixedString originalName;
    openrm::texture::External image;
    ~Display()
    {
        // Remove the Scaleform reference before restoring this private DDS's
        // lookup name. No renderer data or engine reference counts are replaced.
        image.reset();
        if (texture && !originalName.empty() && texture->name=="headMesh") texture->name=originalName;
    }
    Editor& edit() {return head.editor;}
    bool present()
    {
        return texture && texture->rendererTexture &&
            graphics::copyDisplay(output,texture->rendererTexture->resourceView);
    }
    bool init(RE::Actor& actor)
    {
        SKSE::log::info("Sculpt: initializing editor for {:08X}",actor.GetFormID());
        auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
        auto* manager = RE::BSScaleformManager::GetSingleton();
        auto* loader = manager ? manager->imageLoader.get() : nullptr;
        head.editor=Editor{config().sculpt};
        if (!loader || !renderer || !head.capture(actor)) return false;
        SKSE::log::info("Sculpt: creating {}x{} D3D11 view for {} meshes",edit().camera().width,edit().camera().height,edit().meshes().size());
        {
            RenderLock guard(*renderer);
            output = view.create(renderer->GetRuntimeData().forwarder,edit(),head.paints,true);
        }
        if (!output) return false;
        // Use the same game DDS loader as the preview companion. A newly
        // requested NiSourceTexture can already contain a placeholder.
        constexpr auto file = "textures\\interface\\openracemenubackend\\ormbackendsculpt.dds";
        SKSE::log::info("Sculpt: loading private {}x{} display DDS",output.width,output.height);
        RE::NiPointer<RE::BSShaderTextureSet> set{RE::BSShaderTextureSet::Create()};
        if (!set) return false;
        constexpr auto diffuse = RE::BSTextureSet::Texture::kDiffuse;
        set->SetTexturePath(diffuse,file);
        set->SetTexture(diffuse,texture);
        if (!texture || texture->name.empty()) {
            SKSE::log::warn("Sculpt: no display texture for {}",file);
            return false;
        }
        originalName=texture->name;
        const auto path=lower(originalName.c_str());
        if (!path.ends_with("ormbackendsculpt.dds")) {
            SKSE::log::warn("Sculpt: unexpected display texture {}",originalName.c_str());
            return false;
        }
        {
            RenderLock guard(*renderer);
            if (!present()) {
                SKSE::log::warn("Sculpt: incompatible display DDS or device for {}",originalName.c_str());
                return false;
            }
        }
        SKSE::log::info("Sculpt: registering img://headMesh with Scaleform");
        texture->name="headMesh"; // MeshEditor.swf's fixed image URL
        image = openrm::texture::MakeExternal();
        return openrm::texture::Attach(*image,texture.get(),loader->textures);
    }
    void draw()
    {
        if (auto* renderer = RE::BSGraphics::Renderer::GetSingleton()) {
            RenderLock guard(*renderer);
            if ((!view.draw(edit()) || !present()) && !std::exchange(warned,true))
                SKSE::log::warn("Sculpt display update failed");
        }
    }
    bool warned{};
    std::uint64_t failedPublishes{};
    bool publish()
    {
        // A stale display must be reopened. A mask action or release must
        // never retry a rejected geometry change against a later preset.
        if (failedPublishes) return false;
        auto* actor = RE::PlayerCharacter::GetSingleton();
        if (actor && head.publish(*actor)) return true;
        ++failedPublishes;
        SKSE::log::warn("Ignored Sculpt edit after the head or saved offsets changed. Reopen Sculpt before editing");
        return false;
    }
};

// EditorAction is bound separately from the Sculpt handlers. Do not keep
// a previous menu, its renderer or its movie alive for layer requests.
std::atomic<std::weak_ptr<Display>> currentDisplay;

class Session {
public:
    void create(Params& p,RE::RaceSexMenu&)
    {
        if (!config().sculpting) return;
        auto* actor = RE::PlayerCharacter::GetSingleton();
        if (!actor) return;
        if (!display_) {
            entry::cancel();
            auto d = std::make_shared<Display>();
            if (!d->init(*actor)) {
                SKSE::log::warn("Could not create the sculpt editor for {:08X}",actor->GetFormID());
                return;
            }
            display_ = std::move(d);
            display_->movie=reinterpret_cast<std::uintptr_t>(p.movie);
            currentDisplay.store(std::weak_ptr{display_});
            const auto& meshes = display_->edit().meshes();
            auto editable = std::ranges::count_if(meshes,[](const Mesh& m) {return m.surface.morphable;});
            SKSE::log::info("Sculpt editor opened with {} parts, {} morphable",meshes.size(),editable);
            std::size_t loaded{};
            for (const auto& mesh:meshes)
                loaded+=std::ranges::count_if(mesh.original,[](const auto& entry) {return entry.active;});
            SKSE::log::info("Sculpt editor began with {} existing vertex offsets",loaded);
        }
        const auto camera = display_->edit().camera();
        p.movie->CreateObject(p.retVal);
        p.retVal->SetMember("width",camera.width);
        p.retVal->SetMember("height",camera.height);
    }
    void release(Params&,RE::RaceSexMenu&)
    {
        if (display_) {
            std::weak_ptr previous{display_};
            currentDisplay.compare_exchange_strong(previous,std::weak_ptr<Display>{});
            auto& e = display_->edit();
            if (e.end(e.gesture())) display_->publish();
            const auto a=e.activity();
            const auto failed=display_->failedPublishes;
            display_.reset();
            SKSE::log::info("Sculpt editor released with {} geometry actions, {} mask actions, {} mirrored geometry actions, "
                "{} backward steps, {} forward steps, {} rejected publishes",
                a.geometry,a.masks,a.mirrored,a.backwards,a.forwards,failed);
        }
        retireImport();
    }

    void brushes(Params& p,RE::RaceSexMenu&)
    {
        p.movie->CreateArray(p.retVal);
        if (!display_) return;
        const auto brushes=display_->edit().brushes();
        const auto bounds=display_->edit().settings().brushes;
        for (Index i=0; i<brushes.size(); ++i) {
            const auto& b = brushes[i];
            Value object;
            p.movie->CreateObject(&object);
            object.SetMember("type",i);
            object.SetMember("mirror",b.mirror ? 1 : 0);
            const auto property = [&](const std::string& key,float value,auto range) {
                object.SetMember(key.c_str(),double(value));
                object.SetMember((key+"Min").c_str(),double(range[0]));
                object.SetMember((key+"Max").c_str(),double(range[1]));
                object.SetMember((key+"Interval").c_str(),double(range[2]));
            };
            const auto& limits=bounds[i];
            property("radius",b.radius,limits.radius.limits());
            property("strength",b.strength,limits.strength.limits());
            property("falloff",b.falloff,limits.falloff.limits());
            p.retVal->PushBack(object);
        }
    }
    void getTool(Params& p,RE::RaceSexMenu&)
    {
        if (display_) p.retVal->SetNumber(static_cast<Index>(display_->edit().current()));
    }
    void select(Params& p,RE::RaceSexMenu&)
    {
        auto tool = index(p.args[0]);
        if (!tool || !display_) return;
        const bool selected = display_->edit().select(*tool);
        p.retVal->SetBoolean(selected);
        if (selected) display_->draw();
    }
    void setBrush(Params& p,RE::RaceSexMenu&)
    {
        auto tool = index(p.args[0]);
        auto& data = p.args[1];
        if (!tool || !display_ || !data.IsObject()) return;
        const std::weak_ptr original{display_};
        const auto mirror=field(data,"mirror");
        if (!mirror.IsBool() && (!mirror.IsNumber() || !std::isfinite(mirror.GetNumber()))) return;
        Brush brush{number(field(data,"radius")),number(field(data,"strength")),number(field(data,"falloff")),
            mirror.IsBool() ? mirror.GetBool() : mirror.GetNumber()>0};
        if (!display_ || original.lock()!=display_) return;
        const bool changed = display_->edit().setBrush(*tool,brush);
        p.retVal->SetBoolean(changed);
        if (changed) display_->draw();
    }
    void meshes(Params& p,RE::RaceSexMenu&)
    {
        p.movie->CreateArray(p.retVal);
        if (!display_) return;
        Index i = 0;
        const auto display=display_;
        for (const auto& mesh : display->edit().meshes()) {
            const auto& shape = mesh.surface;
            Value row;
            p.movie->CreateObject(&row);
            setString(p,row,"name",shape.name.c_str());
            row.SetMember("meshIndex",i++);
            row.SetMember("vertices",double(shape.points.size()));
            row.SetMember("morphable",shape.morphable);
            row.SetMember("locked",shape.locked);
            row.SetMember("visible",shape.visible);
            row.SetMember("wireframe",shape.wireframe);
            row.SetMember("wfColor",double(shape.wireColor));
            p.retVal->PushBack(row);
        }
    }
    void configure(Params& p,RE::RaceSexMenu&)
    {
        auto i = index(p.args[0]);
        auto& row = p.args[1];
        if (!i || !row.IsObject() || !display_) return;
        if (*i>=display_->edit().meshes().size()) return;
        const std::weak_ptr original{display_};
        const auto& shape=display_->edit().meshes()[*i].surface;
        const auto priorColor=shape.wireColor;
        const auto priorVisible=shape.visible,priorLocked=shape.locked,priorWire=shape.wireframe;
        const auto value=field(row,"wfColor");
        const auto color=value.IsNumber() ? movieBits(value.GetNumber()).value_or(priorColor) : priorColor;
        const auto visible=flag(row,"visible",priorVisible);
        const auto locked=flag(row,"locked",priorLocked);
        const auto wire=flag(row,"wireframe",priorWire);
        if (!display_ || original.lock()!=display_) return;
        const bool ok=display_->edit().configure(*i,visible,locked,wire,color);
        if (ok) display_->draw();
        p.retVal->SetBoolean(ok);
    }
    void radius(Params& p,RE::RaceSexMenu&)
    {
        if (!display_) return;
        auto& e = display_->edit();
        if (p.argCount) {
            if (e.zoom(number(p.args[0]))) display_->draw();
        } else p.retVal->SetNumber(e.camera().radius);
    }
    void hover(Params& p,RE::RaceSexMenu&)
    {
        if (!display_) return;
        auto& e = display_->edit();
        if (e.gesture() == Gesture::paint) return; // DoPaintMesh handles both in one draw.
        const bool old = e.hover().has_value();
        const bool next = e.point(pointer(p));
        if (old || next) display_->draw();
    }
    void begin(Gesture g,Params& p,RE::RaceSexMenu&)
    {
        const bool hit = display_ && display_->edit().begin(g,pointer(p));
        if (hit) display_->draw();
        if (g==Gesture::paint) p.retVal->SetBoolean(hit);
    }
    void drag(Gesture g,Params& p,RE::RaceSexMenu&)
    {
        if (display_ && display_->edit().drag(g,pointer(p),Sampling::single)) display_->draw();
    }
    void end(Gesture g,Params& p,RE::RaceSexMenu&)
    {
        if (!display_) return;
        if (auto a = display_->edit().end(g)) finish(p,{*a});
    }
    void history(int step,Params& p,RE::RaceSexMenu&)
    {
        p.retVal->SetNumber(-1);
        if (!display_) return;
        auto& e = display_->edit();
        const auto previous=e.position();
        int result{};
        if (step<0) result=e.undo();
        else if (step>0) result=e.redo();
        else {
            if (!p.args[0].IsNumber()) return;
            const auto index=p.args[0].GetNumber();
            if (!(index>=INT32_MIN && index<=INT32_MAX)) return;
            result=e.seek(static_cast<int>(index));
        }
        if (previous!=e.position()) {
            display_->publish();
            display_->draw();
        }
        p.retVal->SetNumber(result);
    }
    void clear(Params& p,RE::RaceSexMenu&)
    {
        if (!display_) return;
        const std::weak_ptr original{display_};
        const auto indices=selection(p.args[0],Selection::clear,static_cast<Index>(display_->edit().meshes().size()));
        if (!indices || !display_ || original.lock()!=display_) return;
        std::vector<Action> actions;
        actions.reserve(indices->size());
        for (const auto id:*indices)
            if (auto action=display_->edit().clear(static_cast<Index>(id))) actions.push_back(*action);
        finish(p,actions);
    }
    void importHead(Params& p,RE::RaceSexMenu&)
    {
        retireImport();
        auto& path = p.args[0];
        if (!display_ || !path.IsString() || !path.GetString()) return;
        auto bytes = readHeadFile(gameRoot(),path.GetString());
        if (!bytes) return;
        imported_ = head::readImport(*bytes);
        if (imported_.empty()) return;
        struct Info {Index id;std::string name;std::size_t vertices;};
        std::vector<Info> rows;
        for (const auto& [i,mesh]:imported_) rows.push_back({i,mesh.name,mesh.points.size()});
        p.movie->CreateArray(p.retVal);
        for (const auto& [i,name,size]:rows) {
            Value row;
            p.movie->CreateObject(&row);
            setString(p,row,"name",name.c_str());
            row.SetMember("gIndex",i);
            row.SetMember("vertices",double(size));
            p.retVal->PushBack(row);
        }
    }
    void applyImported(Params& p,RE::RaceSexMenu&)
    {
        if (!display_ || imported_.empty()) return;
        const auto token=importToken_;
        const std::weak_ptr original{display_};
        const auto mapping=selection(p.args[0],Selection::importHead,static_cast<Index>(display_->edit().meshes().size()));
        auto* player=RE::PlayerCharacter::GetSingleton();
        if (!mapping || !display_ || original.lock()!=display_ || token!=importToken_ ||
            !player || !display_->head.current(*player)) return;
        auto actions=head::applyImport(display_->edit(),imported_,*mapping,display_->head.eyes);
        if (!actions) {
            const auto* message=actions.error()==head::ImportError::splitEyes ?
                "Import cancelled. Match the face and eyes together or mask the eye sockets." :
                "Import cancelled. Check the selected parts, vertex order and topology.";
            SKSE::log::warn("{}",message);
            // OpenRaceMenu posts its own success text when this void call
            // returns. Replace that message on the next UI tick, only in
            // the same editor and movie. Never keep a live GFx value here.
            if (auto* tasks=SKSE::GetTaskInterface()) {
                tasks->AddUITask([original,identity=reinterpret_cast<std::uintptr_t>(p.movie),message,
                    generation=display_->head.owner.generation,revision=display_->head.owner.preset] {
                    auto* ui=RE::UI::GetSingleton();
                    if (!ui || original.expired() || generation!=stateGeneration() ||
                        revision!=playerPresetRevision()) return;
                    auto menu=ui->GetMenu<RE::RaceSexMenu>();
                    if (!menu) return;
                    auto movie=menu->uiMovie;
                    if (!movie || reinterpret_cast<std::uintptr_t>(movie.get())!=identity) return;
                    Value text;
                    movie->CreateString(&text,message);
                    movie->Invoke("_root.OpenRaceMenu.status",nullptr,&text,1);
                });
            }
            return;
        }
        SKSE::log::info("Head import changed {} parts",actions->size());
        finish(p,*actions);
    }
    void releaseImport(Params&,RE::RaceSexMenu&) {retireImport();}

private:
    void retireImport()
    {
        ++importToken_;
        imported_.clear();
    }

    static bool makeRow(RE::GFxMovie& movie,Value& row,const Action& action,const std::string& name)
    {
        Value part;
        movie.CreateObject(&row);
        movie.CreateString(&part,name.c_str());
        return row.IsObject() && part.IsString() && describeAction(row,action,part);
    }

    void finish(Params& p,const std::vector<Action>& actions)
    {
        if (actions.empty() || !display_) return;
        if (!display_->publish()) return;
        display_->draw();
        // Take a copy after publishing. The render and appearance locks
        // have been released before invoking the active movie.
        std::vector<std::pair<Action,std::string>> rows;
        for (const auto& a:actions) rows.emplace_back(a,display_->edit().meshes().at(a.mesh).surface.name);
        const std::weak_ptr lifetime{display_};
        const auto generation=display_->head.owner.generation;
        const auto revision=display_->head.owner.preset;
        Value panel;
        if (p.movie->GetVariable(&panel,"_root.OpenRaceMenu.sculpt") && acceptsHistory(panel)) {
            for (const auto& [action,name]:rows) {
                Value row;
                if (!display_ || lifetime.lock()!=display_ || generation!=stateGeneration() ||
                    revision!=playerPresetRevision() || !acceptsHistory(panel)) return;
                if (!makeRow(*p.movie,row,action,name) || !panel.Invoke("addAction",nullptr,&row,1)) {
                    SKSE::log::warn("OpenRaceMenu rejected Sculpt history entry {}",action.id);
                    return;
                }
            }
            return;
        }
        // Original clients receive an asynchronous AddAction. Do not
        // retain history references or GFx objects across this call.
        auto* tasks=SKSE::GetTaskInterface();
        if (!tasks) return;
        tasks->AddUITask([lifetime,rows=std::move(rows),
            identity=reinterpret_cast<std::uintptr_t>(p.movie),generation,revision] {
            try {
                auto* ui=RE::UI::GetSingleton();
                if (!ui || lifetime.expired() || generation!=stateGeneration()) return;
                auto menu=ui->GetMenu<RE::RaceSexMenu>();
                if (!menu) return;
                auto movie=menu->uiMovie;
                if (!movie || reinterpret_cast<std::uintptr_t>(movie.get())!=identity) return;
                for (const auto& [a,name]:rows) {
                    if (lifetime.expired() || generation!=stateGeneration() || revision!=playerPresetRevision() ||
                        menu->uiMovie.get()!=movie.get()) return;
                    Value row;
                    if (!makeRow(*movie,row,a,name)) return;
                    if (!movie->Invoke("_root.AddAction",nullptr,&row,1) && !lifetime.expired() &&
                        !movie->Invoke("_root.RaceSexMenuBaseInstance.RaceSexPanelsInstance.AddAction",nullptr,&row,1))
                        SKSE::log::warn("Sculpt movie rejected action {}",a.id);
                }
            } catch (const std::exception& ex) {
                SKSE::log::warn("Sculpt history notification failed: {}",ex.what());
            }
        });
    }
    std::shared_ptr<Display> display_;
    std::uint64_t importToken_{};
    head::Imported imported_;
};
}  // namespace

void sculptLayerAction(Params& p)
{
    auto& out=p.args[1];
    const auto fail=[&](const char* message) {
        p.retVal->SetBoolean(true);
        setString(p,out,"error",message);
        setString(p,out,"message",message);
    };
    const auto original=currentDisplay.load();
    const auto command=field(out,"command");
    if (!command.IsString() || !command.GetString()) return fail("Choose a Sculpt layer action.");
    const std::string_view op=command.GetString();
    const bool saving=op=="saveProject";
    const bool loading=op=="loadProject";
    const bool project=loading || saving || op=="listProjects";
    documents::Choice file;
    if (saving || loading) file=documents::choice(p,saving);
    LayerOp action{};
    Index target{},value{};
    if (op=="add") action=LayerOp::add;
    else if (!project && op!="list") {
        const auto selected=index(field(out,"index"));
        if (!selected) return fail("Choose an existing Sculpt layer.");
        target=*selected;
        if (op=="select") action=LayerOp::select;
        else if (op=="delete") action=LayerOp::remove;
        else if (op=="visible") {
            const auto visible=field(out,"value");
            if (!visible.IsBool()) return fail("Invalid layer visibility.");
            action=LayerOp::visible;
            value=visible.GetBool() ? 1U : 0U;
        } else if (op=="opacity") {
            const auto opacity=index(field(out,"value"));
            if (!opacity || *opacity>100) return fail("Layer opacity must be between 0 and 100.");
            action=LayerOp::opacity;
            value=*opacity;
        } else return fail("Unknown Sculpt layer action.");
    }
    // Reading a movie property may run ActionScript. Revalidate the exact
    // display, movie and captured head after all reads and before mutation.
    const auto display=original.lock();
    auto* ui=RE::UI::GetSingleton();
    auto* actor=RE::PlayerCharacter::GetSingleton();
    if (!display || currentDisplay.load().lock()!=display || !config().sculpting ||
        display->movie!=reinterpret_cast<std::uintptr_t>(p.movie) || !ui || !actor ||
        display->failedPublishes || !display->head.current(*actor))
        return fail("The head changed. Reopen Sculpt to edit layers.");
    auto menu=ui->GetMenu<RE::RaceSexMenu>();
    if (!menu || menu->uiMovie.get()!=p.movie) return fail("Sculpt is no longer open.");
    auto& editor=display->edit();
    bool changed=false;
    if (project) {
        namespace files=orm::editor::library;
        constexpr auto kind=files::Kind::sculpt;
        const auto id=documents::identity(*actor);
        if (editor.gesture()!=Gesture::none || editor.pending()) return fail("Finish the current stroke first.");
        const auto current=[&]() {
            return currentDisplay.load().lock()==display && RE::PlayerCharacter::GetSingleton()==actor &&
                ui->GetMenu<RE::RaceSexMenu>()==menu && menu->uiMovie.get()==p.movie &&
                !display->failedPublishes && display->head.current(*actor);
        };
        if (op=="listProjects") {
            const auto names=files::list(gameRoot(),kind,id);
            if (!current()) return fail("The head changed. Reopen Sculpt.");
            documents::names(p,names);
        } else if (saving) {
            const auto data=editor.saveProject();
            if (!current()) return fail("The head changed. Reopen Sculpt.");
            const auto result=files::save(gameRoot(),kind,id,file.name,data,file.overwrite,&display->projectPrompt);
            out.SetMember("exists",result==files::Save::exists);
        } else {
            const auto data=files::load(gameRoot(),kind,id,file.name);
            if (!current()) return fail("The head changed. Reopen Sculpt.");
            editor.loadProject(data,[&] {
                if (!current()) return false;
                // HeadCapture publishes all changed hosts together. A rejected
                // comparison leaves the previous layer stack and undo intact.
                try {return display->head.publish(*actor);}
                catch (const std::exception& e) {
                    if (editor.pending()) throw;
                    // The store already accepted the project before a refresh
                    // error. Keep the editor in sync with the committed data.
                    SKSE::log::warn("Project committed but head refresh failed: {}",e.what());
                    return true;
                }
            });
            changed=true;
            display->draw();
        }
    } else if (op!="list") {
        if (editor.gesture()!=Gesture::none) return fail("Finish the current stroke first.");
        if (editor.pending()) return fail("Reopen Sculpt to refresh the current head.");
        const auto result=editor.modifyLayer(action,target,value);
        if (result==LayerResult::invalid)
            return fail("Layer change rejected. Keep 1 to 8 layers and valid vertex positions.");
        changed=result==LayerResult::changed;
        if (changed) {
            if (!display->publish()) return fail("The head changed. Reopen Sculpt to edit layers.");
            display->draw();
        }
    }
    const auto active=editor.activeLayer();
    const auto layers=editor.layers();
    const std::vector<Layer> snapshot(layers.begin(),layers.end());
    Value rows;
    p.movie->CreateArray(&rows);
    for (const auto& layer:snapshot) {
        Value row;
        p.movie->CreateObject(&row);
        setString(p,row,"name",("Layer "+std::to_string(layer.id)).c_str());
        row.SetMember("visible",layer.visible);
        row.SetMember("opacity",layer.opacity);
        rows.PushBack(row);
    }
    out.SetMember("layers",rows);
    out.SetMember("active",active);
    out.SetMember("limit",Editor::maxLayers);
    out.SetMember("resetHistory",changed);
    p.retVal->SetBoolean(false);
}

void exportHead(Params& p)
{
    auto* player=RE::PlayerCharacter::GetSingleton();
    if (!config().headExport || !player) return;
    std::string stem=p.args[0].GetString();
    if (stem.empty() || stem.size()>1024) return;
    auto owner=HeadIdentity::read(*player);
    if (owner.parts.empty()) return;
    // A caller can export without opening Sculpt. Never queue a movie,
    // editor or render resource. Collect the committed FOD on the game task.
    postGame([handle=player->GetHandle(),owner=std::move(owner),stem=std::move(stem)] {
        try {
            auto target=handle.get();
            if (!target || !config().headExport || !owner.current(*target)) {
                SKSE::log::warn("Cancelled head export after a character or head change");
                return;
            }
            HeadCapture head;
            if (!head.capture(*target) || head.owner!=owner || !head.exportFiles(*target,stem))
                SKSE::log::warn("Head export failed for {}",stem);
        } catch (const std::exception& ex) {
            SKSE::log::error("Head capture failed: {}",ex.what());
        }
    });
}

bool bindSculpt(RE::GFxMovieView* movie,RE::GFxValue* root)
{
    auto session = std::make_shared<Session>();
    const auto call = [&](auto method,auto... args) {return std::bind_front(method,session,args...);};
    const Binding bindings[] = {
        {"CreateMorphEditor",0,call(&Session::create)},
        {"ReleaseMorphEditor",0,call(&Session::release)},
        {"GetActionLimit",0,[](Params& p,auto&) {p.retVal->SetNumber(Editor::limit);}},
        {"GetBrushes",0,call(&Session::brushes)},
        {"GetCurrentBrush",0,call(&Session::getTool)},
        {"SetCurrentBrush",1,call(&Session::select)},
        {"SetBrushData",2,call(&Session::setBrush)},
        {"GetMeshes",0,call(&Session::meshes)},
        {"SetMeshData",2,call(&Session::configure)},
        {"GetMeshCameraRadius",0,call(&Session::radius)},
        {"SetMeshCameraRadius",1,call(&Session::radius)},
        {"DoHoverMesh",2,call(&Session::hover)},
        {"BeginPaintMesh",2,call(&Session::begin,Gesture::paint)},
        {"DoPaintMesh",2,call(&Session::drag,Gesture::paint)},
        {"EndPaintMesh",0,call(&Session::end,Gesture::paint)},
        {"BeginRotateMesh",2,call(&Session::begin,Gesture::rotate)},
        {"DoRotateMesh",2,call(&Session::drag,Gesture::rotate)},
        {"EndRotateMesh",0,call(&Session::end,Gesture::rotate)},
        {"BeginPanMesh",2,call(&Session::begin,Gesture::pan)},
        {"DoPanMesh",2,call(&Session::drag,Gesture::pan)},
        {"EndPanMesh",0,call(&Session::end,Gesture::pan)},
        {"UndoAction",0,call(&Session::history,-1)},
        {"RedoAction",0,call(&Session::history,1)},
        {"GoToAction",1,call(&Session::history,0)},
        {"ClearSculptData",1,call(&Session::clear)},
        {"ImportHead",1,call(&Session::importHead)},
        {"LoadImportedHead",1,call(&Session::applyImported)},
        {"ReleaseImportedHead",0,call(&Session::releaseImport)},
    };
    if (!bindMovie(movie,root,bindings)) return false;
    SKSE::log::info("Bound {} sculpt functions",std::size(bindings));
    return true;
}

}  // namespace orm::plugin
