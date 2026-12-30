// SPDX-License-Identifier: GPL-3.0-or-later
#include "HeadPartCatalog.h"
#include "PreviewScene.h"

#include <iostream>
#include <stdexcept>

namespace {
using namespace openrm;

void check(bool ok,const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

HeadPart make(std::uint32_t id,PartKind kind,bool playable,bool extra=false)
{
    HeadPart part;
    part.id=id;
    part.kind=kind;
    part.name="Part"+std::to_string(id);
    part.model.path=part.name+".nif";
    part.playable=playable;
    part.extra=extra;
    return part;
}

void run()
{
    // Two non-playable faces can still supply the context for a unisex
    // slider. Its children include a playable extra and a nested NPC part.
    auto male=make(1,PartKind::kFace,false);
    male.male=true;
    auto female=make(2,PartKind::kFace,false);
    female.female=true;
    auto hair=make(3,PartKind::kHair,true);
    hair.extras={4,5,6,4};
    auto attachment=make(4,PartKind::kMisc,true,true);
    attachment.extras={7,3};
    auto helper=make(5,PartKind::kMisc,false,true);
    auto removed=make(6,PartKind::kMisc,true);
    removed.deleted=true;
    auto linked=make(7,PartKind::kMisc,false);
    auto npc=make(8,PartKind::kBrows,false);
    auto jobs=MakeCatalog({male,female,hair,attachment,helper,removed,linked,npc});
    check(jobs.size()==2,"NPC-only parts or attached extras got standalone thumbnails");
    for (const auto& job:jobs) {
        check(job.formID==3 && job.models.size()==5,"Lost a model or duplicated an attachment");
        check(job.models[0].mannequin && job.models[0].path==
            (job.variant==Variant::kFemale ? female : male).model.path,"Lost the context head");
        check(job.models[1].path==hair.model.path && job.models[2].path==attachment.model.path &&
              job.models[3].path==linked.model.path && job.models[4].path==helper.model.path,
              "Changed composite model traversal");
    }
    check(jobs[0].variant==Variant::kMale && jobs[1].variant==Variant::kFemale,"Lost a sex variant");

    // Extended player sliders have their playable bit cleared before the
    // vanilla menu can index its seven slots. Keep their independent images.
    auto extended=make(9,static_cast<PartKind>(7),false);
    auto customExtra=make(10,static_cast<PartKind>(7),true,true);
    auto missing=make(11,PartKind::kHair,true);
    auto reset=make(12,PartKind::kMisc,true);
    reset.model.path.clear();
    jobs=MakeCatalog({extended,customExtra,missing,reset});
    check(jobs.size()==3,"Unexpected extended, reset or missing-asset eligibility");
    const auto find=[&](auto id){return std::ranges::find(jobs,id,&Job::formID);};
    check(find(9u)!=jobs.end() && find(12u)!=jobs.end(),"Lost an extended slider or a reset");
    const auto target=find(11u);
    check(target!=jobs.end(),"A missing player asset was filtered");
    bool failed=false;
    try {
        (void)LoadScene(*target,[](const std::string&){return Bytes{};});
    } catch (const std::runtime_error&) {
        failed=true;
    }
    check(failed,"Missing player geometry must still report a failure");
}
} // namespace

int main()
try {
    run();
    std::cout<<"Thumbnail catalog checks passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
