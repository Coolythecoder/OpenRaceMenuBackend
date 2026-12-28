# Work on a private copy. Multiple upstream targets include these headers
# through relative paths, and the AE build can share the dependency checkout.
if(ORM_SKYRIM_VR)
    set(legacy_native "${CMAKE_CURRENT_BINARY_DIR}/vr-native")
    set(legacy_runtime "Skyrim VR")
else()
    set(legacy_native "${CMAKE_CURRENT_BINARY_DIR}/se-native")
    set(legacy_runtime "Skyrim 1.5.97")
endif()
file(GLOB_RECURSE native_files CONFIGURE_DEPENDS RELATIVE "${native}" "${native}/*")
foreach(relative IN LISTS native_files)
    if(relative STREQUAL "previews/src/PresetActor.cpp")
        configure_file("${CMAKE_CURRENT_LIST_DIR}/LegacyPreview.cpp" "${legacy_native}/${relative}" @ONLY)
    else()
        configure_file("${native}/${relative}" "${legacy_native}/${relative}" COPYONLY)
    endif()
endforeach()
set(native "${legacy_native}")

function(legacy_replace relative original replacement)
    set(path "${native}/previews/${relative}")
    file(READ "${path}" code)
    string(FIND "${code}" "${original}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Missing ${legacy_runtime} adaptation in ${relative}: ${original}")
    endif()
    string(REPLACE "${original}" "${replacement}" code "${code}")
    file(WRITE "${path}" "${code}")
endfunction()

# CommonLibSSE BSResourceNiBinaryStream, BSScaleformExternalTexture and MessageBoxMenu.
legacy_replace(src/GameData.cpp "REL::ID(71014)" "REL::ID(69636)")
legacy_replace(src/GameData.cpp "REL::ID(71016)" "REL::ID(69638)")
legacy_replace(include/ExternalTexture.h
    "REL::ID(REL::Module::get().version() >= SKSE::RUNTIME_SSE_1_6_1130 ? 443440 : 82317)" "REL::ID(80294)")
legacy_replace(include/compat/NativeMessageBox.h "MESSAGE_BOX_ID = 52269" "MESSAGE_BOX_ID = 51420")
# Keep DescribePreset and the context menu. Complete render requests before
# they enqueue texture generation or start building the independent actor.
legacy_replace(src/PresetPipeline.cpp "a_request.error = a_description.error;"
    "a_request.error = a_description.error.empty() ? \"3D preset preview unavailable on ${legacy_runtime}\" : a_description.error;")
