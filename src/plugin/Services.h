#pragma once

#include "State.h"
#include "orm/AttachmentJobs.h"
#include "orm/ActorUpdates.h"
#include "orm/FormTags.h"

namespace orm::plugin::services {

IActorUpdateManager& actorUpdates();
ActorUpdates::Counts pendingUpdates();
IFormTagInterface& formTags();
IAttachmentInterface& attachments();
bool registerAttachments(RE::BSScript::IVirtualMachine* vm);
orm::attachments::List pendingAttachments();
orm::attachments::Queue& attachmentQueue();
void resumeAttachments();
void pollAttachments();
void pollUpdates();
void cancelAttachments();
void resetAttachments();
bool tracksAttachments(RE::FormID id);
void releaseAttachments(RE::FormID id);
ICommandInterface* installCommands();
void initialize();
void restored(Update kind,RE::FormID id);
void onRefresh(RE::Actor& actor);
void release(RE::FormID id);
void cancelUpdates(RE::FormID id);
bool tracksParts(RE::FormID id);
void releaseParts(RE::FormID id);
bool watching();
std::vector<std::string> tags(RE::FormID id);
FormTags::Labels labels(std::uint32_t part);

}  // namespace orm::plugin::services
