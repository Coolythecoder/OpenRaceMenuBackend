// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <utility>

namespace orm::materials {

// Clone may return an existing object, including another member of the
// source chain. Inspect the entire chain before calling Clone (which can
// itself follow next), then validate every result before changing links.
template<class Property,class Clone>
bool copyControllers(Property& destination,Property& source,Clone clone)
{
    if (&destination==&source) return false;
    using Pointer=decltype(source.controllers);
    std::array<Pointer,128> originals{},copies{};
    const auto contains=[](const auto& entries,std::size_t count,const Pointer& item) {
        for (std::size_t i=0;i<count;++i) if (entries[i].get()==item.get()) return true;
        return false;
    };
    std::size_t count=0;
    for (auto p=source.controllers;p;p=p->next) {
        if (count==originals.size() || contains(originals,count,p)) return false;
        originals[count++]=p;
    }
    for (std::size_t i=0;i<count;++i) {
        auto node=clone(*originals[i]);
        if (!node || contains(originals,count,node) || contains(copies,i,node) ||
            (node->target && node->target!=&source && node->target!=&destination)) return false;
        copies[i]=std::move(node);
    }
    Pointer first;
    while (count) {
        auto& node=copies[--count];
        node->target=&destination;
        node->next=std::move(first);
        first=std::move(node);
    }
    destination.controllers=std::move(first);
    return true;
}

// Compose a private chain in the template's index order. The disposable
// property owns only native blend controllers. Build and check all direct
// curves first, so a failure leaves both source and destination untouched.
template<class Property,class Tracks,class Accept,class Make>
bool installControllers(Property& destination,Property* managed,const Tracks& tracks,Accept accept,Make make)
{
    using Pointer=decltype(destination.controllers);
    std::array<Pointer,128> channels{};
    if (managed==&destination || tracks.size()>channels.size()) return false;
    auto current=managed ? managed->controllers : Pointer{};
    std::size_t count{};
    for (const auto& track:tracks) {
        if (!track.valid()) return false;
        Pointer part;
        if (track.blend) {
            if (!current || current->target!=managed || !accept(*current,track)) return false;
            part=current;
            current=part->next;
        } else {
            part=make(track);
            if (!part || part->next || part->target) return false;
        }
        for (std::size_t i=0;i<count;++i) if (channels[i].get()==part.get()) return false;
        channels[count++]=std::move(part);
    }
    if (current) return false;
    if (managed) managed->controllers.reset();
    Pointer head;
    while (count) {
        auto& part=channels[--count];
        part->target=&destination;
        part->next=std::move(head);
        head=std::move(part);
    }
    destination.controllers=std::move(head);
    return true;
}

} // namespace orm::materials
