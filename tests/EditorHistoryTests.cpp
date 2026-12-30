// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/EditorHistory.h"
#include "orm/EditorLibrary.h"
#include "orm/Cosave.h"
#include "orm/Preset.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace {
using namespace orm::editor;
namespace fs=std::filesystem;
constexpr Identity player{52,1};

void check(bool ok,const char* why)
{
    if (!ok) throw std::runtime_error(why);
}

void rejects(auto operation)
{
    try {operation();}
    catch (const std::invalid_argument&) {return;}
    throw std::runtime_error("Invalid editor data accepted");
}

struct Fixture {
    fs::path root=fs::temp_directory_path()/
        ("orm-history-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::path folder=root/"Data/SKSE/Plugins/CharGen/OpenRaceMenu";
    fs::path draft=folder/"Editor-52-1.recovery";
    Fixture() {check(fs::create_directory(root),"Private fixture unavailable");}
    ~Fixture()
    {
        std::error_code ec;
        fs::remove_all(root,ec);
    }
};

std::string snapshot(int weight)
{
    orm::Preset p;
    p.weight=static_cast<float>(weight);
    p.parts.push_back({0,123,"Skyrim.esm|00007B"});
    p.presets={1,2,3,4};
    p.morphs.resize(19);
    p.extra.body["Hips"]["OBody"]=0.45F;
    p.tints.push_back({2,0x12ABCDEF,"actors/character/tints/mask.dds"});
    return orm::serializePreset(p,0,0);
}

std::string contents(const fs::path& path)
{
    std::ifstream in(path,std::ios::binary);
    check(bool(in),"Expected recovery file");
    return std::string(std::istreambuf_iterator<char>(in),{});
}

void write(const fs::path& path,const std::string& bytes)
{
    std::ofstream out(path,std::ios::binary);
    out<<bytes;
    out.close();
    check(bool(out),"Fixture write failed");
}

void transactions()
{
    Fixture f;
    History h;
    const auto a=snapshot(12),b=snapshot(48),c=snapshot(60);
    rejects([&] {h.checkpoint(a);});
    rejects([&] {h.begin(f.root,{0,0});});
    rejects([&] {h.begin(f.root,{52,2});});
    h.begin(f.root,player);
    check(h.identity()==player && h.checkpoint(a) && !h.checkpoint(a),"Baseline or duplicate");
    check(!h.status().saved && !fs::exists(f.folder) && !h.prepare(Action::undo),"Baseline performed a write");
    check(h.checkpoint(b) && h.status().undo==1 && h.status().saved,"First edit");
    const auto bytes=contents(f.draft);
    rejects([&] {h.checkpoint("{}");});
    rejects([&] {h.checkpoint(std::string(orm::cosave::maxJson+1,' '));});
    rejects([&] {h.checkpoint(orm::serializePreset({},0,0));});
    auto undo=h.prepare(Action::undo);
    check(undo && undo->json==a && !h.prepare(Action::redo),"Missing undo payload");
    undo->json=c;
    check(!h.commit(*undo) && contents(f.draft)==bytes && h.status().undo==1,"Uncommitted or altered move changed history");
    undo=h.prepare(Action::undo);
    check(undo && h.commit(*undo) && !h.commit(*undo),"Repeated commit");
    auto redo=h.prepare(Action::redo);
    check(redo && redo->json==b && !h.checkpoint(a) && h.commit(*redo),"Deduplication discarded redo");
    undo=h.prepare(Action::undo);
    check(undo && h.commit(*undo) && h.checkpoint(c) && !h.prepare(Action::redo),"Editing did not branch");
    check(!h.commit(*redo),"Stale move crossed branches");
    auto old=h.prepare(Action::undo);
    h.begin(f.root,{player.race,0});
    check(!fs::exists(f.draft) && !h.status().undo && !h.status().recovery,"Context switch retained state");
    h.checkpoint(a);
    h.checkpoint(c);
    check(old && !h.commit(*old) && h.finish() && fs::is_empty(f.folder),"Old move accepted or file leaked");
}

void comparisons()
{
    Fixture f;
    History h;
    const auto a=snapshot(10),b=snapshot(45),c=snapshot(90);
    rejects([&]{h.remember(Slot::a);});
    h.begin(f.root,player);
    h.checkpoint(a);
    check(!h.status().hasA && !h.status().hasB && !h.prepare(Action::recallA),"Empty comparison slots");
    h.remember(Slot::a);
    check(h.status().hasA && !h.status().hasB && !fs::exists(f.folder),"Pinning baseline wrote a preset");
    h.checkpoint(b);
    h.remember(Slot::b);
    auto first=h.prepare(Action::recallA);
    check(first && first->json==a && h.commit(*first) && h.status().undo==2,"Could not apply A");
    auto undo=h.prepare(Action::undo);
    check(undo && undo->json==b && h.commit(*undo),"A/B recall lost the previous appearance");
    auto same=h.prepare(Action::recallB);
    check(same && h.commit(*same) && h.status().redo==1 && h.status().undo==1,"Identical recall lost redo");
    auto stale=h.prepare(Action::recallA);
    h.remember(Slot::a);
    check(stale && !h.commit(*stale),"Replaced comparison was still applicable");
    h.checkpoint(c);
    h.remember(Slot::a);
    for (int i=0;i<40;++i) h.checkpoint(snapshot(i));
    auto evicted=h.prepare(Action::recallB);
    check(evicted && evicted->json==b && h.commit(*evicted),"Comparison was evicted with history");
    auto replacement=h.prepare(Action::recallA);
    check(replacement && replacement->json==c && h.commit(*replacement),"Slot overwrite affected other slot");
    h.begin(f.root,{53,1});
    h.checkpoint(a);
    check(!h.status().hasA && !h.status().hasB && !h.prepare(Action::recallB),"Comparisons crossed races");
    h.remember(Slot::b);
    check(h.finish() && !h.status().hasB && !fs::exists(f.draft),"Comparison leaked on exit");
}

void savedLooks()
{
    Fixture f;
    History h;
    namespace files=orm::editor::library;
    using enum files::Kind;
    const auto owner=lookIdentity("Skyrim.esm",52,1);
    check(owner=="skyrim.esm|000034/1" && lookIdentity("SKYRIM.ESM",0x15000034,1)==owner,
        "Regular race identity depends on plugin order");
    check(lookIdentity("Elf.esp",0xFE123123,0)==lookIdentity("elf.ESP",0xFE456123,0) &&
        lookIdentity("Elf.esp",0xFE123123,0)!=lookIdentity("Elf.esp",0xFE123123,1),
        "Light race identity lost sex or depended on load order");
    rejects([]{lookIdentity("Foo.esp",0xFF000123,0);});
    rejects([]{lookIdentity("Foo.esp",1,2);});
    const auto a=snapshot(10),b=snapshot(45),c=snapshot(90);
    rejects([&]{h.loadLook(Slot::a,a);});
    h.begin(f.root,player);
    h.checkpoint(a);
    rejects([&]{(void)h.look(Slot::a);});
    h.remember(Slot::a);
    h.checkpoint(b);
    check(files::save(f.root,look,owner,"Example",h.look(Slot::a),false)==files::Save::written,
        "Saving A picked up live B");
    check(h.finish() && !fs::exists(f.draft),"A saved look retained the recovery file");
    h.begin(f.root,player);
    h.checkpoint(c);
    h.remember(Slot::a);
    h.loadLook(Slot::b,files::load(f.root,look,owner,"Example"));
    check(h.look(Slot::a)==c && h.look(Slot::b)==a && !h.status().undo && !fs::exists(f.draft),
        "Loading a look changed appearance or overwrote the other slot");
    auto saved=h.prepare(Action::recallB);
    rejects([&]{h.loadLook(Slot::b,"{}");});
    check(saved && saved->fromLibrary() && saved->json==a && h.commit(*saved),
        "Invalid look displaced a good slot");
    auto undo=h.prepare(Action::undo);
    check(undo && undo->json==c && !undo->fromLibrary() && h.commit(*undo),"Saved look undo");
    saved=h.prepare(Action::recallB);
    h.loadLook(Slot::b,b);
    check(saved && !h.commit(*saved) && h.status().redo==1,"Replacing a look retained a stale recall");
    h.remember(Slot::b);
    check(!h.prepare(Action::recallB)->fromLibrary(),"Stored slot still marked as imported");
    check(h.finish() && files::load(f.root,look,owner,"Example")==a,"A saved look changed on close");
}

void recovery()
{
    Fixture f;
    const auto a=snapshot(10),b=snapshot(20),c=snapshot(30);
    {
        History abandoned;
        abandoned.begin(f.root,player);
        abandoned.checkpoint(a);
        abandoned.checkpoint(b);
        // No orderly close. The destructor must not discard the last draft.
    }
    const auto bytes=contents(f.draft);
    History reopened;
    reopened.begin(f.root,{player.race,0});
    check(!reopened.status().recovery,"Recovered a different sex");
    reopened.begin(f.root,{53,1});
    check(!reopened.status().recovery,"Recovered a different race");
    reopened.begin(f.root,player);
    check(reopened.status().recovery && !reopened.prepare(Action::recover),"Recovery before capturing current state");
    reopened.checkpoint(c);
    reopened.remember(Slot::a);
    reopened.checkpoint(a);
    auto compare=reopened.prepare(Action::recallA);
    check(compare && reopened.commit(*compare) && reopened.status().recovery && contents(f.draft)==bytes,
        "Comparison changed a pending recovery");
    auto move=reopened.prepare(Action::recover);
    check(move && move->json==b && !reopened.status().saved && contents(f.draft)==bytes,"Prior draft overwritten");
    check(reopened.finish() && contents(f.draft)==bytes,"Closing destroyed an unclaimed draft");
    reopened.begin(f.root,player);
    reopened.checkpoint(c);
    check(!reopened.commit(*move),"Reused a prior session token");
    move=reopened.prepare(Action::recover);
    check(move && reopened.commit(*move) && !reopened.status().recovery && reopened.status().saved,"Recovery failed");
    auto rollback=reopened.prepare(Action::undo);
    check(rollback && rollback->json==c,"Recovery was not reversible");
    check(reopened.finish() && !fs::exists(f.draft),"Owned draft left behind");

    write(f.draft,bytes);
    reopened.begin(f.root,player);
    reopened.checkpoint(c);
    check(reopened.dismiss() && !reopened.status().recovery && !fs::exists(f.draft),"Dismissal kept prior draft");
    write(f.draft,bytes);
    reopened.begin(f.root,player);
    reopened.checkpoint(c);
    reopened.checkpoint(a);
    check(reopened.dismiss() && reopened.status().saved && contents(f.draft).ends_with(a),"Dismissal lost new progress");
    check(reopened.finish(),"Clean close after dismissal");
}

void collisions()
{
    Fixture f;
    History first,second;
    first.begin(f.root,player);
    first.checkpoint(snapshot(7));
    first.checkpoint(snapshot(8));
    second.begin(f.root,player);
    second.checkpoint(snapshot(7));
    first.checkpoint(snapshot(9));
    check(!second.prepare(Action::recover) && second.status().blocked && !second.dismiss(),
        "Stale editor could recover or dismiss another session's update");
    second.begin(f.root,player);
    second.checkpoint(snapshot(7));
    check(second.dismiss() && second.checkpoint(snapshot(9)),"Replacement session");
    const auto newer=contents(f.draft);
    first.checkpoint(snapshot(10));
    check(first.status().blocked && !first.status().saved && !first.finish() && contents(f.draft)==newer,
        "A stale session overwrote or removed a newer identical draft");
    check(second.finish(),"Current owner could not clean up");
    const auto mismatched=f.folder/"Editor-53-1.recovery";
    write(mismatched,newer);
    first.begin(f.root,{53,1});
    check(first.status().blocked && !first.status().recovery && first.finish() && contents(mismatched)==newer,
        "Cross-race recovery through a renamed file");
    for (const auto& malformed:{newer.substr(0,newer.size()-1),newer+"X",std::string("garbage"),
            std::string("ORM-Editor-1 2 52 1 2\n{}")}) {
        write(f.draft,malformed);
        first.begin(f.root,player);
        first.checkpoint(snapshot(1));
        first.checkpoint(snapshot(2));
        check(first.status().blocked && !first.status().recovery && first.status().undo==1 &&
            !first.status().saved && !first.dismiss(),"Malformed draft accepted or broke memory history");
        first.finish();
        check(contents(f.draft)==malformed,"Unrecognized data was replaced");
    }
}

void boundaries()
{
    Fixture f;
    History h;
    h.begin(f.root,player);
    for (std::size_t i=0;i<History::maxEntries+3;++i) h.checkpoint(snapshot(static_cast<int>(i)));
    check(h.status().undo==History::maxEntries-1 && h.status().redo==0,"History did not evict oldest edit");
    while (auto move=h.prepare(Action::undo)) check(h.commit(*move),"Undo through retained edits");
    check(!h.checkpoint(snapshot(3)) && h.status().redo==History::maxEntries-1,"Evicted wrong item");
    h.finish();
    const auto other=f.root/"other.jslot";
    write(other,"untouched");
    std::error_code ec;
    fs::create_hard_link(other,f.draft,ec);
    if (!ec) {
        h.begin(f.root,player);
        h.checkpoint(snapshot(12));
        h.checkpoint(snapshot(13));
        check(h.status().blocked && contents(other)=="untouched" && fs::equivalent(other,f.draft),"Hard link overwritten");
        h.finish();
        fs::remove(f.draft);
    }
    const auto redirected=f.root/"redirected";
    fs::create_directory(redirected);
    fs::remove(f.folder);
    fs::create_directory_symlink(redirected,f.folder,ec);
    if (!ec) {
        h.begin(f.root,player);
        h.checkpoint(snapshot(2));
        h.checkpoint(snapshot(3));
        check(h.status().blocked && fs::is_empty(redirected),"Wrote through linked ancestor");
    }
}
} // namespace

int main()
try {
    transactions();
    comparisons();
    savedLooks();
    recovery();
    collisions();
    boundaries();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
