#include "orm/BodyGen.h"
#include "obm/Core.h"

#include <iostream>
#include <stdexcept>

int main()
try {
    orm::BodyGen rules;
    rules.templates(R"(
        # name, variant, selector, range
        Lean = Waist@-0.25,Height@0.2:0.6
        Mix = Wrist@0.1|Shoulder@0.3 / Neck@-0.3
        Broken = X@nan
        Blank = X@
    )");
    rules.assignments(R"(
        All|Female|BretonRace=Lean,Mix
        Pack.esm|0xF234|Male,Other.esm|AB+FactionEditor = Lean
        Pack.esp|All=Missing|Lean
        All|Female=Broken
        Pack.esp|invalid=Lean
        All|Female=Blank
    )");
    if (rules.rules().size() != 3) throw std::runtime_error("Invalid template mapping");
    const auto& first = rules.rules().at(0);
    const auto& second = rules.rules().at(1);
    if (first.female != true || first.race != "bretonrace" || second.npc != 0xF234 ||
        second.female != false || second.factions.size() != 2 || rules.rules()[2].female) {
        throw std::runtime_error("Incorrect BodyGen selector");
    }
    std::mt19937 rng(42);
    for (int i = 0; i < 100; ++i) {
        const auto values = rules.evaluate(first, rng);
        if (values.size() != 3 || values.at("Waist") != -0.25F || values.at("Height") < 0.2F ||
            values.at("Height") > 0.6F) throw std::runtime_error("Bad BodyGen choice");
    }
    orm::BodyGen distribution;
    distribution.templates("Multi=Height@1,Height@-0.75,Wrist@0\nLater=Neck@2\n");
    distribution.templates("LATER=Neck@3\n");
    distribution.assignments(R"(
        All|NordRace=Multi
        Pack.esm|All|NordRace,One+Two=Later
        Pack.esm|AB|Female=Multi,Later
        Pack.esm|CD|Female=
        Pack.esm|EF
        Pack.esm|11=Missing
        All|Male=Missing|Later
    )", orm::BodyGen::MissingTemplate::maskEarlier);
    const auto& r = distribution.rules();
    if (r.size() != 7 || r[0].female || r[1].female || r[0].race != "nordrace" ||
        r[1].race != "nordrace" || r[1].mod != "pack.esm" || r[1].factions.size() != 2 ||
        r[2].female != true || r[6].female != false || !r[3].choices.empty() ||
        !r[4].choices.empty() || !r[5].choices.empty() || r[6].choices.size() != 1)
        throw std::runtime_error("Race, sex, empty or missing template selector");
    orm::BodyGenIndex index;
    const std::array<unsigned,2> chain{0xAB, 0xA0};
    const std::array<unsigned,2> required{1, 2};
    const std::array<unsigned,3> present{3, 2, 1};
    if (index.assign(r[0], 0, chain[0], true, true, "NordRace", {}, {}) ||
        index.assign(r[0], 0, chain[1], false, true, "BretonRace", {}, {}) ||
        !index.assign(r[0], 0, chain[1], false, true, "NordRace", {}, {}) ||
        index.find(chain, true) != 0 || index.find(chain, false) != 0 ||
        index.assign(r[1], 1, chain[1], false, false, "NordRace", required, present) ||
        index.assign(r[1], 1, chain[1], false, true, "NordRace", required, std::span(present).first(2)) ||
        !index.assign(r[1], 1, chain[1], false, true, "NordRace", required, present) ||
        !index.assign(r[2], 2, chain[0], true, false, "", {}, {}) ||
        index.find(chain, true) != 2 || index.find(chain, false) != 1 || index.size() != 2)
        throw std::runtime_error("Filtered root, child or gender selection");
    if (index.candidates()!=std::array<std::size_t,2>{1,2} || distribution.templateCount()!=2)
        throw std::runtime_error("BodyGen diagnostics should count resolved candidates and templates once");
    index.assign(r[6], 6, chain[1], false, true, "", {}, {});
    if (index.find(chain, false) != 6 || index.find(chain, true) != 2 ||
        index.find({}, false) || distribution.evaluate(r[6], rng).at("Neck") != 3)
        throw std::runtime_error("Late definition, independent genders or inheritance");
    const std::array<unsigned,2> excluded{0xCD, 0xA0};
    index.assign(r[3], 3, excluded[0], true, true, "", {}, {});
    if (index.find(excluded, true) != 3 || index.find(excluded, false) != 6 ||
        !distribution.evaluate(r[3], rng).empty())
        throw std::runtime_error("An empty child rule must suppress inheritance");

    obm::Values selected;
    const auto count = distribution.evaluate(r[2], rng, [&](const auto& name, float value) {
        selected[name] = value;
    });
    if (count != 3 || selected.size() != 2 || selected.at("Height") != -0.75F || selected.contains("Wrist"))
        throw std::runtime_error("Count nonzero selections, last duplicate value wins");
    obm::Store store;
    store.set(1, "Processed", "OBody", 0);
    if (store.applyKey(1, "RSMBodyGen", selected, true) || store.hasName(1, "Height") ||
        !store.applyKey(2, "RSMBodyGen", selected, true) || store.applyKey(2, "RSMBodyGen", selected, true) ||
        !store.applyKey(1, "RSMBodyGen", selected, false) || !store.has(1, "Processed", "OBody"))
        throw std::runtime_error("Automatic generation must preserve marker ownership");
    const auto revision = store.snapshot(1).revision;
    try {
        store.applyKey(1, "RSMBodyGen", {{"Height",1.0F}, {"Neck",NAN}}, false);
        throw std::runtime_error("Unexpected invalid assignment");
    } catch (const obm::Error&) {}
    if (store.snapshot(1).revision != revision || store.total(1,"Height") != -0.75F)
        throw std::runtime_error("A failed assignment changed the store");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
