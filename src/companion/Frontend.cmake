# Rebuild the pinned native front end against the same CommonLib as our
# backend. The existing OpenRaceMenu interface files stay in the user's mod.
if(NOT FETCHCONTENT_SOURCE_DIR_OPENRM_FRONTEND AND EXISTS "${PROJECT_SOURCE_DIR}/frontend/source/actionscript/OpenRaceMenu/openracemenu/EditorTools.as")
    set(FETCHCONTENT_SOURCE_DIR_OPENRM_FRONTEND "${PROJECT_SOURCE_DIR}/frontend")
endif()
FetchContent_Declare(openrm_frontend
    URL https://codeload.github.com/Coolythecoder/open-racemenu/zip/1b59c579f66c9f7f7230f86aa662f1ee084f3afa
    URL_HASH SHA256=c36c938a46f45d87ca2612b063acb6ffd9effc283ece5f5e74786c59e1487048
    SOURCE_SUBDIR native-sources-only)
FetchContent_Declare(nifly
    URL https://codeload.github.com/ousnius/nifly/zip/cca0a770094bb962fb28ea1fec5ea903e68fda8e
    URL_HASH SHA256=a638a96e8043d29ec9667365a9d333733ba1d99c223645e0197a2fc503710317
    SYSTEM)
FetchContent_MakeAvailable(openrm_frontend)
include("${openrm_frontend_SOURCE_DIR}/cmake/Version.cmake")
if(NOT OPENRM_VERSION STREQUAL "1.0.1")
    message(FATAL_ERROR "The companion requires OpenRaceMenu 1.0.1 sources")
endif()
set(native "${openrm_frontend_SOURCE_DIR}/source/native")
if(NOT EXISTS "${native}/previews/include/BackendPaints.h")
    message(FATAL_ERROR "Use the pinned OpenRaceMenu fork or clear the old FETCHCONTENT_SOURCE_DIR_OPENRM_FRONTEND override")
endif()
if(ORM_SKYRIM_VR)
    # An old FetchContent source override must never select the desktop hooks.
    file(READ "${native}/previews/src/Hooks.cpp" hook_source)
    if(NOT hook_source MATCHES "bool Compatible\\(\\)" OR NOT hook_source MATCHES "ORM_SKYRIM_VR")
        message(FATAL_ERROR "The VR target requires the matching Coolythecoder/open-racemenu fork")
    endif()
endif()
if(ORM_SKYRIM_1597 OR ORM_SKYRIM_VR)
    include("${CMAKE_CURRENT_LIST_DIR}/LegacyFrontend.cmake")
endif()
add_subdirectory("${native}/previews" frontend)
# Exercise the same head-part catalog that the game companion receives.
if(BUILD_TESTING)
    add_executable(ThumbnailCatalogTests tests/ThumbnailCatalogTests.cpp)
    target_link_libraries(ThumbnailCatalogTests PRIVATE preview_scene)
    target_compile_options(ThumbnailCatalogTests PRIVATE /bigobj /utf-8 /Zc:preprocessor)
    add_test(NAME ThumbnailCatalog COMMAND ThumbnailCatalogTests)
    # Performance fixtures ship with the matching frontend. Keep the older
    # pinned tree usable for source compatibility checks.
    if(EXISTS "${native}/previews/include/PreviewDDS.h")
        foreach(name StartupDemand PartTextureMemory)
            add_executable(${name}Tests "${native}/previews/tests/${name}Tests.cpp")
            target_link_libraries(${name}Tests PRIVATE preview_scene)
            target_compile_options(${name}Tests PRIVATE /bigobj /utf-8 /Zc:preprocessor)
            add_test(NAME ${name} COMMAND ${name}Tests)
        endforeach()
        add_executable(PresetMemoryTests "${openrm_frontend_SOURCE_DIR}/tests/preset-memory.cpp")
        target_compile_features(PresetMemoryTests PRIVATE cxx_std_23)
        add_test(NAME PresetMemory COMMAND PresetMemoryTests)
        set_tests_properties(StartupDemand PartTextureMemory PresetMemory PROPERTIES TIMEOUT 90)
    endif()
endif()
# Older pinned companions also schedule NPC records and attachments for their
# own pictures. Backport the fork's player-only selection until the pin advances.
set(catalog_header "${native}/previews/include/HeadPartCatalog.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${catalog_header}")
file(READ "${catalog_header}" catalog_code)
set(old_selection "(!part.extra || part.playable)")
string(FIND "${catalog_code}" "${old_selection}" old_selection_position)
if(NOT old_selection_position EQUAL -1)
    string(REPLACE "${old_selection}" "!part.extra && (part.playable || part.kind > PartKind::kBrows)"
        catalog_code "${catalog_code}")
    set(catalog_dir "${CMAKE_CURRENT_BINARY_DIR}/adapted-previews/catalog")
    file(GENERATE OUTPUT "${catalog_dir}/HeadPartCatalog.h" CONTENT "${catalog_code}")
    set_source_files_properties("${native}/previews/src/GameData.cpp" TARGET_DIRECTORY OpenRaceMenu
        PROPERTIES INCLUDE_DIRECTORIES "${catalog_dir}")
    if(BUILD_TESTING)
        target_include_directories(ThumbnailCatalogTests BEFORE PRIVATE "${catalog_dir}")
    endif()
endif()
# The companion reads the same settings for startup thumbnails and for each
# menu. Layer only visual overrides after the pinned reader has parsed the
# player's openrm.ini. Leave the upstream writer and Apprentice reader intact.
set(settings_source "${native}/previews/src/Settings.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${settings_source}")
file(READ "${settings_source}" settings_code)
string(REGEX MATCHALL "return settings" settings_returns "${settings_code}")
list(LENGTH settings_returns settings_count)
if(NOT settings_count EQUAL 1 OR NOT settings_code MATCHES "return settings;")
    message(FATAL_ERROR "Pinned OpenRaceMenu settings reader changed")
endif()
string(REPLACE "return settings;" "orm::skin::apply(settings, a_path);\n\t\treturn settings;"
    settings_code "${settings_code}")
set(settings_copy "${CMAKE_CURRENT_BINARY_DIR}/adapted-previews/Settings.cpp")
file(GENERATE OUTPUT "${settings_copy}" CONTENT "#include \"SkinSettings.h\"\n${settings_code}")
set_property(TARGET openrm_settings PROPERTY SOURCES "${settings_copy}")
target_include_directories(openrm_settings PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
if(BUILD_TESTING)
    add_executable(ReskinSettingsTests tests/ReskinSettingsTests.cpp)
    target_link_libraries(ReskinSettingsTests PRIVATE openrm_settings)
    target_include_directories(ReskinSettingsTests PRIVATE include)
    orm_warnings(ReskinSettingsTests)
    add_test(NAME ReskinSettings COMMAND ReskinSettingsTests "${PROJECT_SOURCE_DIR}/config/skin.ini")
endif()
# Retain local symbols for crash diagnosis without publishing the path to them.
target_link_options(OpenRaceMenu PRIVATE "$<$<CONFIG:Release>:/PDBALTPATH:OpenRaceMenu.pdb>")
FetchContent_GetProperties(nifly)
# Test the exact preset parser used by the companion. A separately selected
# checkout remains available for portable and compatibility builds.
if(BUILD_TESTING AND NOT TARGET PresetInteropTests)
    add_executable(PresetInteropTests tests/PresetInteropTests.cpp)
    target_link_libraries(PresetInteropTests PRIVATE orm_core preset_core)
    target_compile_options(PresetInteropTests PRIVATE /bigobj /utf-8 /Zc:preprocessor)
    add_test(NAME PresetInterop COMMAND PresetInteropTests)
endif()
if(BUILD_TESTING)
    find_program(ORM_NODE_EXECUTABLE NAMES node nodejs)
    if(ORM_NODE_EXECUTABLE)
        if(EXISTS "${openrm_frontend_SOURCE_DIR}/tests/editor-tools.js")
            add_test(NAME EditorToolsUI COMMAND "${ORM_NODE_EXECUTABLE}"
                "${openrm_frontend_SOURCE_DIR}/tests/editor-tools.js")
        endif()
        if(EXISTS "${openrm_frontend_SOURCE_DIR}/tests/preset-browsing.js")
            add_test(NAME PresetBrowsing COMMAND "${ORM_NODE_EXECUTABLE}"
                "${openrm_frontend_SOURCE_DIR}/tests/preset-browsing.js")
        endif()
        add_executable(CameraInteropTests tests/CameraInteropTests.cpp)
        target_link_libraries(CameraInteropTests PRIVATE orm_core nlohmann_json::nlohmann_json)
        orm_warnings(CameraInteropTests)
        add_test(NAME CameraInterop COMMAND "${ORM_NODE_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/CameraInterop.js"
            "${openrm_frontend_SOURCE_DIR}/source/actionscript/OpenRaceMenu/openracemenu"
            "$<TARGET_FILE:CameraInteropTests>")
        add_executable(SliderInteropTests tests/SliderInteropTests.cpp)
        target_link_libraries(SliderInteropTests PRIVATE orm_core nlohmann_json::nlohmann_json)
        orm_warnings(SliderInteropTests)
        add_test(NAME SliderInterop COMMAND "${ORM_NODE_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/SliderInterop.js"
            "${openrm_frontend_SOURCE_DIR}/source/actionscript/OpenRaceMenu/openracemenu"
            "$<TARGET_FILE:SliderInteropTests>")
    endif()
endif()
target_include_directories(OpenRaceMenuBackend SYSTEM PRIVATE
    "${native}/previews/include")
# Keep the pinned dependency unchanged. Adapt its four game-task submissions
# in build-directory copies and use a local queue in the preview DLL. Each
# DLL owns its callbacks, heap allocations and task cancellation state.
set(preview_src "${native}/previews/src")
target_include_directories(OpenRaceMenu PRIVATE "${PROJECT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/src/plugin"
    "${preview_src}")
target_compile_definitions(OpenRaceMenu PRIVATE OPENRM_BACKEND_API=1)
target_sources(OpenRaceMenu PRIVATE "${PROJECT_SOURCE_DIR}/src/plugin/GameQueue.cpp")
foreach(unit IN ITEMS PresetPipeline PresetRuntime MenuDialogs main)
    set(original "${preview_src}/${unit}.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" code)
    if(unit STREQUAL "main")
        string(REPLACE "#include \"Runtime.h\"" "#include \"orm/RuntimeTarget.h\"" code "${code}")
        string(REPLACE "openrm::SupportedRuntime(a_skse)" "orm::runtime::accepts(a_skse)" code "${code}")
        string(REPLACE "openrm::AddressLibraryMetadata(v)" "orm::runtime::metadata(v)" code "${code}")
        string(REPLACE "SKSE::Init(a_skse);" "orm::runtime::initialize(a_skse, SKSEPlugin_Version);" code "${code}")
        if(NOT code MATCHES "orm::runtime::accepts" OR NOT code MATCHES "orm::runtime::metadata" OR NOT code MATCHES "orm::runtime::initialize")
            message(FATAL_ERROR "Pinned preview runtime contract changed")
        endif()
        string(REPLACE "case SKSE::MessagingInterface::kPreLoadGame:"
            "case SKSE::MessagingInterface::kInputLoaded:\n\t\torm::plugin::installGamePulse();\n\t\tbreak;\n\tcase SKSE::MessagingInterface::kPreLoadGame:" code "${code}")
        string(REPLACE "openrm::dialogs::Cancel();" "orm::plugin::resetGameTasks();\n\t\topenrm::dialogs::Cancel();" code "${code}")
        if(NOT code MATCHES "installGamePulse" OR NOT code MATCHES "resetGameTasks")
            message(FATAL_ERROR "Pinned preview lifecycle changed")
        endif()
    else()
        string(REPLACE "SKSE::GetTaskInterface()->AddTask(" "orm::plugin::postGame(" code "${code}")
        string(REGEX MATCHALL "orm::plugin::postGame" scheduled "${code}")
        list(LENGTH scheduled count)
        if(unit STREQUAL "PresetRuntime")
            set(expected 2)
        else()
            set(expected 1)
        endif()
        if(NOT count EQUAL expected OR code MATCHES "GetTaskInterface")
            message(FATAL_ERROR "Pinned preview tasks changed in ${unit}")
        endif()
        if(unit STREQUAL "PresetRuntime")
            # The usual completion guard runs inside the queued closure.
            # A load can cancel that closure before the guard is constructed.
            string(REPLACE "previewActor->ReleaseForLoad();" "engineOutstanding = false;\n\t\tpreviewActor->ReleaseForLoad();" code "${code}")
            if(NOT code MATCHES "engineOutstanding = false;[ \t\r\n]+previewActor->ReleaseForLoad")
                message(FATAL_ERROR "Pinned preview cancellation changed")
            endif()
        endif()
    endif()
    set(copy "${CMAKE_CURRENT_BINARY_DIR}/adapted-previews/${unit}.cpp")
    file(GENERATE OUTPUT "${copy}" CONTENT "#include \"GameQueue.h\"\n${code}")
    set_source_files_properties("${original}" TARGET_DIRECTORY OpenRaceMenu PROPERTIES HEADER_FILE_ONLY ON)
    target_sources(OpenRaceMenu PRIVATE "${copy}")
endforeach()
# Replace the upstream SKEE appearance client with the independent adapter.
set_property(TARGET skee_compat PROPERTY SOURCES "${CMAKE_CURRENT_LIST_DIR}/Appearance.cpp")
target_include_directories(skee_compat PRIVATE "${PROJECT_SOURCE_DIR}/include")
install(TARGETS OpenRaceMenu RUNTIME DESTINATION SKSE/Plugins COMPONENT Mod)
install(FILES "${openrm_frontend_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    "${openrm_frontend_SOURCE_DIR}/LICENSE" DESTINATION "${docdir}/OpenRaceMenu" COMPONENT Mod)
install(FILES "${nifly_SOURCE_DIR}/LICENSE" DESTINATION "${docdir}/nifly" COMPONENT Mod)
