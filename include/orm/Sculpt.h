#pragma once

#include "orm/AppearanceData.h"
#include "orm/SculptSettings.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>

namespace orm::sculpt {

using Index = std::uint32_t;
using Triangle = std::array<std::uint16_t,3>;
struct UV {float u{},v{};};
struct Point {float x{},y{};};
struct Basis {
    Vec3 x{1,0,0}, y{0,1,0}, z{0,0,1}, origin{};
    [[nodiscard]] Vec3 vector(Vec3 p) const;
    [[nodiscard]] Vec3 localVector(Vec3 p) const;
    [[nodiscard]] Vec3 transform(Vec3 p) const;
    [[nodiscard]] Vec3 inverse(Vec3 p) const;
    [[nodiscard]] bool valid() const;
};

struct Surface {
    std::string name, host, model;
    Index part{};
    Basis basis;  // local NIF vertices to common head coordinates
    std::vector<Vec3> points;
    std::vector<Triangle> triangles;
    std::vector<UV> uv;
    std::uint32_t wireColor{0xffc0e2ff};
    bool morphable{}, locked{}, visible{true}, wireframe{}, primary{};
    // Optional undeformed NIF positions in the same vertex order and head
    // coordinates as points. Consumed once, when the editor builds topology.
    std::vector<Vec3> mirrorReference;
    // Only a decoded NIF can establish that the shape had no shader.
    bool shaderlessTemplate{};
    [[nodiscard]] bool physicsHelper(bool extraPart,bool liveShader) const
    {
        return extraPart && !primary && !morphable && shaderlessTemplate && !liveShader;
    }
};

struct MirrorPlane {
    Vec3 normal{1,0,0};
    float offset{};
    [[nodiscard]] float distance(Vec3 p) const;
    [[nodiscard]] Vec3 point(Vec3 p) const;
    [[nodiscard]] Vec3 vector(Vec3 delta) const;
    [[nodiscard]] Vec3 tangent(Vec3 delta) const;
};

struct Mesh {
    Surface surface;
    std::vector<Vec3> rest, normals;
    // The saved local delta is more precise than the difference between
    // two rounded points in display space. Allocate only for loaded hosts.
    struct Original {Vec3 delta{}; bool active{};};
    std::vector<Original> original;
    // Some older inputs omit the mesh count. Preserve that distinction
    // when undo restores exactly the original set of active offsets.
    Index originalsWithoutCount{};
    [[nodiscard]] bool usesOriginal(std::size_t i) const {return !original.empty() && original[i].active;}
    std::vector<std::uint8_t> masked, boundary;
    // Two other corners per incident face. Repetition preserves face multiplicity.
    std::vector<std::vector<std::uint16_t>> neighbors;
    std::vector<std::uint16_t> seam;
    // Reciprocal partners of welded vertices. A self match is on the midline.
    static constexpr std::uint16_t unpaired = 0xffffU;
    std::vector<std::uint16_t> mirror;
    MirrorPlane plane;
    std::uint64_t revision{1};
    void rebuild();
    [[nodiscard]] SculptHost offsets() const;
};

struct Orbit { Vec3 xyz{}; float w{1}; };

struct Camera {
    Point pan;
    Orbit orbit;
    float radius{32}, fov{45};
    Vec3 target;
    Index width{1024}, height{1024};
    [[nodiscard]] float scale() const;
    [[nodiscard]] Basis axes() const;
    [[nodiscard]] Vec3 project(Vec3 point) const;
    [[nodiscard]] Vec3 plane(Point p,float depth=0) const;
};

enum class Tool : Index { mask, unmask, inflate, deflate, move, smooth };
struct Brush {
    float radius{0.5F}, strength{0.01F}, falloff{1.F};
    bool mirror{true};
    [[nodiscard]] float influence(float distance) const;
};

struct Hit {
    Index mesh{};
    Vec3 point, normal;
    float depth{};
    std::optional<Vec3> opposite;
};

enum class Sampling { interpolate, single };
enum class Gesture { none, rotate, pan, paint };
enum class Kind : Index { stroke = 1, clearMask, clearSculpt, importMesh };
struct Action {
    int id{};
    Index mesh{}, vertices{};
    Kind kind{};
    Tool tool{};
    bool mirror{};
    [[nodiscard]] bool geometry() const {
        return kind!=Kind::clearMask && (kind!=Kind::stroke || (tool!=Tool::mask && tool!=Tool::unmask));
    }
};

// Per native editor, independent of the bounded undo stack. Count actions
// with vertex changes only, and actual cursor movement even for GoToAction.
struct Activity {
    std::uint64_t geometry{}, masks{}, mirrored{}, backwards{}, forwards{};
};

// Only an explicit project carries separate layers across sessions. The
// mesh remains the visible composite for drawing, export and co-saves.
struct Layer {
    Index id{1};
    bool visible{true};
    Index opacity{100};
    bool operator==(const Layer&) const=default;
};
enum class LayerOp { add, select, visible, opacity, remove };
enum class LayerResult { invalid, unchanged, changed };

class Editor {
public:
    static constexpr int limit = 512;
    static constexpr Index maxMeshes = 256;
    static constexpr Index maxPoints = 1'000'000;
    static constexpr Index maxTriangles = 2'000'000;
    static constexpr Index maxLayers = 8;
    static constexpr std::size_t maxProjectBytes = 64U*1024U*1024U;
    using Result = std::optional<Action>;

    explicit Editor(Settings settings = {});
    [[nodiscard]] const Settings& settings() const {return settings_;}
    bool add(Surface mesh, const SculptHost* initial = nullptr);
    void frame();
    [[nodiscard]] const std::vector<Mesh>& meshes() const {return meshes_;}
    [[nodiscard]] const Camera& camera() const {return view_;}
    [[nodiscard]] Tool current() const {return tool_;}
    [[nodiscard]] const std::array<Brush,6>& brushes() const {return brushes_;}
    [[nodiscard]] const Brush& brush() const {return brushes_[static_cast<Index>(tool_)];}
    [[nodiscard]] const Activity& activity() const {return activity_;}
    [[nodiscard]] int position() const {return cursor_;}
    [[nodiscard]] std::size_t actions() const {return history_.size();}
    [[nodiscard]] Gesture gesture() const {return gesture_;}
    [[nodiscard]] std::optional<Hit> hover() const {return hover_;}
    [[nodiscard]] std::optional<Hit> pick(Point screen, bool editableOnly = true) const;

    [[nodiscard]] std::span<const Layer> layers() const {return layers_;}
    [[nodiscard]] Index activeLayer() const {return activeLayer_;}
    [[nodiscard]] bool layerEditable() const;
    [[nodiscard]] LayerResult modifyLayer(LayerOp op, Index index=0, Index value=0);
    [[nodiscard]] std::string saveProject() const;
    // A live caller supplies its normal synchronous publication path. An
    // unsuccessful compare rolls the mesh back without losing stroke undo.
    // Without a callback, validated project changes remain pending.
    void loadProject(std::string_view bytes,const std::function<bool()>& publish={});

    bool configure(Index mesh, bool visible, bool locked, bool wire, Index rgb);
    bool select(Index tool);
    bool setBrush(Index tool, Brush brush);
    bool zoom(float radius);
    bool point(Point screen);
    bool begin(Gesture kind, Point screen);
    bool drag(Gesture kind, Point screen, Sampling sampling = Sampling::interpolate);
    Result end(Gesture kind);
    Result clear(Index mesh, bool mask = false);
    [[nodiscard]] bool canImport(Index mesh,std::span<const Vec3> points) const;
    Result importMesh(Index mesh, std::span<const Vec3> points);
    int goTo(int action);
    int seek(int action);
    int undo();
    int redo();
    // Export all touched hosts into an independent snapshot.
    void write(AppearanceData& look) const;

    // Live edits are conditional on the data last observed in this session.
    // Compute offsets before taking the appearance lock. A multi-part change
    // either passes every host check or leaves the whole appearance alone.
    class Publication {
        friend class Editor;
        const Editor* owner_{};
        std::uint64_t revision_{};
        std::map<std::string,Index> hosts_;
        std::map<std::string,SculptHost> writes_;
        std::map<Index,SculptHost> next_;
    };
    [[nodiscard]] bool pending() const {return !pending_.empty();}
    [[nodiscard]] Publication prepare() const;
    [[nodiscard]] bool publish(Publication& batch,AppearanceData& look);

private:
    struct Delta {
        std::uint16_t i;
        bool oldMask:1, newMask:1, wasOriginal:1, isOriginal:1;
        Vec3 before, after;
    };
    struct Change {Action action; std::vector<Delta> deltas;};
    enum class Side { primary, paired, midline, fallback };
    struct Handle {std::uint16_t i,source; float weight; Side side;};
    std::optional<Hit> cast(Vec3 start, Vec3 forward, bool editableOnly) const;
    void remember(std::uint16_t i);
    std::vector<Handle> affected(const Hit& hit) const;
    bool paint(const Hit& hit);
    void move(Point screen);
    void start(Index mesh,bool geometry);
    Result commit(Kind kind);
    void apply(const Change& c, bool after);

    struct Shape {
        std::vector<Vec3> points;
        std::vector<bool> original;
    };
    struct Contribution {
        std::vector<std::array<double,3>> offsets;
        std::vector<bool> replaced;
    };
    struct LayerPart {
        Shape base;
        Shape opening;
        std::map<Index,Contribution> edits; // keyed by stable layer id
    };
    [[nodiscard]] Contribution freeze(const LayerPart& part,const Mesh& mesh) const;
    static bool composite(Shape& out,const LayerPart& part,const Mesh& mesh,
        std::span<const Layer> layers,Index active=0,const Contribution* draft=nullptr);
    bool compose(Index changed,std::span<const Layer> layers);
    std::map<Index,LayerPart> layerParts_;
    std::vector<Layer> layers_{Layer{}};
    Index activeLayer_{},lastLayerId_{1};

    Settings settings_;
    std::vector<Mesh> meshes_;
    std::array<Brush,6> brushes_{};
    Tool tool_{Tool::inflate};
    Camera view_;
    std::optional<Hit> hover_, anchor_;
    Point origin_, last_, panStart_;
    Orbit orbitStart_;
    Gesture gesture_{};
    Index active_{}, totalPoints_{}, totalFaces_{};
    std::vector<Handle> handles_;
    std::vector<Delta> changes_;
    std::vector<int> marked_;
    Activity activity_;
    std::vector<Change> history_;
    std::set<Index> touched_,pending_;
    std::map<Index,SculptHost> expected_;
    std::uint64_t revision_{};
    int cursor_{-1};
};

}  // namespace orm::sculpt
