#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "orm/interop/IPluginInterface.h"

namespace orm {

class FormTags final : public IFormTagInterface {
public:
    using ID=std::uint32_t;
    using Form=RE::TESForm*;
    using Labels=std::vector<std::pair<std::string,std::string>>;
    FormTags(ID (*id)(Form),Form (*resolve)(ID)) : id_(id),resolve_(resolve) {}
    ID GetVersion() override;
    void Revert() override;
    bool AddTag(Form,const char*) override;
    bool RemoveTag(Form,const char*) override;
    bool HasTags(Form) override;
    bool HasTag(Form,const char*) override;
    void GetTags(Form,TagVisitor&) override;
    void GetForms(FormVisitor&) override;
    bool AddPartTag(ID,const char*,const char*) override;
    bool RemovePartTag(ID,const char*) override;
    bool HasPartTags(ID) override;
    bool HasPartTag(ID,const char*) override;
    void GetPartTags(ID,PartTagVisitor&) override;

    std::vector<std::string> tags(ID) const;
    Labels labels(ID) const;
private:
    struct Tag {std::string key,name,label;};
    using Table=std::map<ID,std::vector<Tag>>;
    bool insert(Table&,ID,const char*,const char* label);
    bool remove(Table&,ID,const char*);
    bool has(const Table&,ID,const char* tag=nullptr) const;
    ID (*id_)(Form);
    Form (*resolve_)(ID);
    mutable std::mutex mutex_;
    Table forms_,parts_;
};

}  // namespace orm
