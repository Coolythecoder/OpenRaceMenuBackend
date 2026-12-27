#pragma once

#include "orm/Materials.h"
#include "orm/Migration.h"

#include <mutex>

namespace orm {

// Short, read-only projections of the co-save store. All results own their
// storage. The caller can enter the engine or a plugin visitor after return.
class AppearanceReader {
    using Subject=migration::Subject;
    using Store=std::map<Subject,AppearanceData>;
    std::mutex& mutex_;
    const Store& rows_;

    // Call only while holding mutex_.
    const AppearanceData* find(Subject key) const;
public:
    AppearanceReader(std::mutex& mutex,const Store& rows) : mutex_(mutex),rows_(rows) {}
    std::optional<Property> property(Subject,const materials::Target&,std::uint16_t key,std::int16_t index) const;
    bool overlays(Subject) const;
    std::optional<std::uint32_t> hair(Subject) const;
    AppearanceData materialsFor(Subject,std::optional<materials::Kind> kind={}) const;
    AppearanceData transformsFor(Subject,std::optional<bool> first={}) const;
    Properties transform(Subject,bool first,const char* node,const char* key) const;
    std::vector<std::string> transformNames(Subject,bool first) const;
    std::vector<std::string> transformKeys(Subject,bool first,std::string_view node) const;
    std::string destination(Subject,bool first,std::string_view node) const;
};

}  // namespace orm
