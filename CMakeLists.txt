cmake_minimum_required(VERSION 3.25)
project(OpenRaceMenuBackend VERSION 1.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
option(ORM_BUILD_PLUGIN "Build the Skyrim SKSE plugin" ${WIN32})
option(ORM_SKYRIM_1597 "Target Skyrim SE 1.5.97 only, using its original object layouts" OFF)
option(ORM_SKYRIM_VR "Target Skyrim VR 1.4.15 only (experimental)" OFF)
if(ORM_SKYRIM_1597 AND ORM_SKYRIM_VR)
    message(FATAL_ERROR "Skyrim VR and SE require separate object layouts and build directories")
endif()
include(CTest)
include(FetchContent)

set(JSON_BuildTests OFF)
set(JSON_Install OFF)
FetchContent_Declare(nlohmann_json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
    URL_HASH SHA512=6cc1e86261f8fac21cc17a33da3b6b3c3cd5c116755651642af3c9e99bb3538fd42c1bd50397a77c8fb6821bc62d90e6b91bcdde77a78f58f2416c62fc53b97d
    SYSTEM)
FetchContent_MakeAvailable(nlohmann_json)

set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tinyxml2
    URL https://codeload.github.com/leethomason/tinyxml2/tar.gz/refs/tags/11.0.0
    URL_HASH SHA512=8a6ddd48c96bc4287437d5b5ca62c131c4416c57310b664c9088ca9c1ac9f4d43d16c1bad03f82dc5588d9486752f510d631609a3930f1d4243f12184ad1c5f9
    SYSTEM)
FetchContent_MakeAvailable(tinyxml2)

set(orm_candidates "${CMAKE_CURRENT_BINARY_DIR}/candidates")
file(MAKE_DIRECTORY "${orm_candidates}")
file(GLOB_RECURSE orm_source_files CONFIGURE_DEPENDS LIST_DIRECTORIES false
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" include/* src/* tests/* tools/* scripts/* config/* .github/*)
list(FILTER orm_source_files EXCLUDE REGEX "(__pycache__/|[.]pyc$)")
# Keep the Windows build command short as the source and test trees grow.
list(PREPEND orm_source_files .gitignore CMakeLists.txt CMakePresets.json vcpkg.json
    LICENSE README.md THIRD_PARTY_NOTICES.md PARITY_MATRIX.md IMPLEMENTATION_PROGRESS.md
    KNOWN_ISSUES.md RUNTIME_TESTS.md CONFIGURATION.md CHANGELOG.md RELEASE_NOTES.md VR.md)
list(JOIN orm_source_files "\n" orm_source_list)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/source-files.txt"
    CONTENT "${orm_source_list}\n" NEWLINE_STYLE LF)
add_custom_target(source_zip
    COMMAND "${CMAKE_COMMAND}" -E tar cf
        "${orm_candidates}/${PROJECT_NAME}-${PROJECT_VERSION}-source.zip"
        --format=zip "--files-from=${CMAKE_CURRENT_BINARY_DIR}/source-files.txt"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)

function(orm_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /external:W0)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(orm_core STATIC src/PresetFiles.cpp src/Camera.cpp src/Preset.cpp src/Configuration.cpp
    src/EditorHistory.cpp src/EditorLibrary.cpp src/PresetSelection.cpp src/PresetRepair.cpp
    src/obm/Core.cpp src/obm/Shading.cpp src/obm/SkinStream.cpp src/obm/WeightPair.cpp
    src/NativeAPI.cpp src/AppearanceData.cpp src/AppearanceReader.cpp src/Legacy.cpp src/BodyGen.cpp
    src/Face.cpp src/Materials.cpp src/PaintLibrary.cpp src/OverlayProvider.cpp src/Dyes.cpp src/TintRules.cpp src/Sculpt.cpp src/SculptProject.cpp src/Characters.cpp
    src/Commands.cpp src/ActorUpdates.cpp src/FormTags.cpp src/TransformRecords.cpp src/FaceAPI.cpp src/TintAPI.cpp src/Migration.cpp src/Restore.cpp src/AttachmentJobs.cpp src/LegacyAttachments.cpp src/Skeleton.cpp)
target_include_directories(orm_core PUBLIC include)
target_link_libraries(orm_core PRIVATE nlohmann_json::nlohmann_json tinyxml2::tinyxml2)
orm_warnings(orm_core)

if(BUILD_TESTING)
    add_executable(CosaveCheck tools/CosaveCheck.cpp)
    target_link_libraries(CosaveCheck PRIVATE orm_core)
    orm_warnings(CosaveCheck)
    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME Inventory COMMAND "${Python3_EXECUTABLE}" -B
            "${PROJECT_SOURCE_DIR}/tests/InventoryTests.py")
        add_test(NAME PlayerFace COMMAND "${Python3_EXECUTABLE}" -B
            "${PROJECT_SOURCE_DIR}/tests/PlayerFaceTests.py")
        add_test(NAME SaveComparison COMMAND "${Python3_EXECUTABLE}" -B
            "${PROJECT_SOURCE_DIR}/tests/SaveComparisonTests.py" "$<TARGET_FILE:CosaveCheck>")
    endif()
    add_executable(MorphAssetCheck tools/MorphAssetCheck.cpp)
    target_link_libraries(MorphAssetCheck PRIVATE orm_core)
    add_executable(FaceAssetCheck tools/FaceAssetCheck.cpp)
    target_link_libraries(FaceAssetCheck PRIVATE orm_core)
    foreach(test IN ITEMS Camera OBodyPreview PresetFiles Sliders Preset PresetSelection PresetRepair EditorHistory EditorLibrary Appearance AppearanceReader Preview BodyCore BodyCache BodyShading SkinStream NativeAPI ActorUpdates ActorWork GameTask GameQueue TransformRecords BodyGen Face HeadParts Menu Materials PaintLibrary PaintLoad Dyes Sculpt Characters Commands FaceAPI Migration Restore PluginOrder AttachmentJobs LegacyAttachments LatentStack Skeleton SkeletonScene Configuration MovieContract)
        add_executable(${test}Tests tests/${test}Tests.cpp)
        target_link_libraries(${test}Tests PRIVATE orm_core)
        orm_warnings(${test}Tests)
        add_test(NAME ${test} COMMAND ${test}Tests)
    endforeach()
    add_test(NAME LargePreset COMMAND CharactersTests --large)
    add_test(NAME BodyLimits COMMAND BodyCoreTests --limits)
    set_tests_properties(BodyLimits PROPERTIES RUN_SERIAL TRUE)
    target_compile_definitions(ConfigurationTests PRIVATE
        ORM_DEFAULT_INI="${PROJECT_SOURCE_DIR}/config/OpenRaceMenuBackend.ini")
    set(ORM_FRONTEND_SOURCE "" CACHE PATH "Local OpenRaceMenu checkout for the optional interoperability test")
    if(ORM_FRONTEND_SOURCE)
        FetchContent_Declare(glaze
            URL https://codeload.github.com/stephenberry/glaze/tar.gz/refs/tags/v8.1.0
            URL_HASH SHA512=750f1b0cec2cf1242f4627215bf156d56cce659e15a7e9ba1c407ff9bf56bb9cd028b92337bb98710ceb106ba687db0c4557764171cabc5feb53c74eb363af29
            SOURCE_SUBDIR header-only)
        FetchContent_MakeAvailable(glaze)
        set(previews "${ORM_FRONTEND_SOURCE}/source/native/previews")
        add_executable(PresetInteropTests tests/PresetInteropTests.cpp "${previews}/src/PresetDocument.cpp")
        target_include_directories(PresetInteropTests PRIVATE "${previews}/include" "${glaze_SOURCE_DIR}/include")
        target_link_libraries(PresetInteropTests PRIVATE orm_core)
        if(MSVC)
            target_compile_options(PresetInteropTests PRIVATE /bigobj /utf-8 /Zc:preprocessor)
        endif()
        add_test(NAME PresetInterop COMMAND PresetInteropTests)
    endif()
endif()

if(ORM_BUILD_PLUGIN)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The SKSE plugin requires an x64 MSVC developer shell.")
    endif()
    set(ENABLE_SKYRIM_VR ${ORM_SKYRIM_VR})
    if(ORM_SKYRIM_VR)
        set(ENABLE_SKYRIM_AE OFF)
        set(ENABLE_SKYRIM_SE OFF)
        add_compile_definitions(ORM_SKYRIM_VR=1)
    elseif(ORM_SKYRIM_1597)
        set(ENABLE_SKYRIM_AE OFF)
        set(ENABLE_SKYRIM_SE ON)
        add_compile_definitions(ORM_SKYRIM_1597=1)
    else()
        set(ENABLE_SKYRIM_AE ON)
        set(ENABLE_SKYRIM_SE OFF)
    endif()
    set(BUILD_TESTS OFF)
    set(COMMONLIB_ENABLE_IPO OFF)
    set(SKSE_SUPPORT_PATCH_SAFETY OFF) # No trampolines or code patches
    # CommonLib 7.2 exposes the typed RaceSexMenu slider and part arrays.
    FetchContent_Declare(CommonLibSSE
        URL https://codeload.github.com/alandtse/CommonLibSSE-NG/zip/7a60f4de794095d7b0f8928d1b930a52e9a7da83
        URL_HASH SHA256=aa122a6039080cf0ff0df667e301204cc97be30645f5ef5ac5e43b771ecd3f37
        SYSTEM)
    FetchContent_MakeAvailable(CommonLibSSE)
    if(ORM_SKYRIM_VR)
        include(src/companion/OpenVR.cmake)
        if(BUILD_TESTING)
            add_executable(VRPreflightTests tests/VRPreflightTests.cpp)
            target_include_directories(VRPreflightTests PRIVATE include)
            target_link_libraries(VRPreflightTests PRIVATE CommonLibSSE::CommonLibSSE)
            add_test(NAME VRPreflight COMMAND VRPreflightTests)
        endif()
    endif()

    find_package(directxtex CONFIG REQUIRED)
    add_library(orm_graphics STATIC src/graphics/Composite.cpp src/graphics/SculptView.cpp
        src/graphics/DDS.cpp src/graphics/IndexBuffer.cpp)
    target_include_directories(orm_graphics PUBLIC include)
    target_compile_definitions(orm_graphics PUBLIC NOMINMAX)
    target_link_libraries(orm_graphics PRIVATE orm_core Microsoft::DirectXTex d3d11 d3dcompiler)
    orm_warnings(orm_graphics)
    if(BUILD_TESTING)
        # Independent host and provider declarations exercise the x64
        # delay-functor registry ABI without loading the game or the SKSE DLL.
        add_library(DelayProvider SHARED tests/DelayProvider.cpp)
        target_link_libraries(DelayProvider PRIVATE orm_core)
        orm_warnings(DelayProvider)
        add_executable(DelayHost tests/DelayHost.cpp)
        target_link_libraries(DelayHost PRIVATE DelayProvider)
        orm_warnings(DelayHost)
        add_test(NAME DelayHost COMMAND DelayHost)
        add_executable(GraphicsTests tests/GraphicsTests.cpp)
        target_link_libraries(GraphicsTests PRIVATE orm_graphics Microsoft::DirectXTex)
        orm_warnings(GraphicsTests)
        add_test(NAME Graphics COMMAND GraphicsTests)
        add_executable(EffectsTests tests/EffectsTests.cpp)
        target_link_libraries(EffectsTests PRIVATE orm_graphics Microsoft::DirectXTex)
        orm_warnings(EffectsTests)
        add_test(NAME Effects COMMAND EffectsTests)
        add_executable(SculptViewTests tests/SculptViewTests.cpp)
        target_link_libraries(SculptViewTests PRIVATE orm_graphics)
        orm_warnings(SculptViewTests)
        add_test(NAME SculptView COMMAND SculptViewTests)
    endif()

    add_library(orm_diagnostics STATIC src/plugin/Diagnostics.cpp)
    orm_warnings(orm_diagnostics)
    if(BUILD_TESTING)
        add_executable(DiagnosticsTests tests/DiagnosticsTests.cpp)
        target_link_libraries(DiagnosticsTests PRIVATE orm_diagnostics)
        orm_warnings(DiagnosticsTests)
        add_test(NAME Diagnostics COMMAND DiagnosticsTests)
    endif()

    add_library(OpenRaceMenuBackend SHARED
        src/plugin/Plugin.cpp
        src/plugin/DirectAPI.cpp
        src/plugin/Appearance.cpp
        src/plugin/State.cpp
        src/plugin/FaceRuntime.cpp
        src/plugin/HeadCapture.cpp
        src/plugin/SculptMenu.cpp
        src/plugin/MenuEvents.cpp
        src/plugin/EditorEntry.cpp
        src/plugin/Shader.cpp
        src/plugin/Visuals.cpp
        src/plugin/Items.cpp
        src/plugin/InventoryTint.cpp
        src/plugin/NativeTints.cpp
        src/plugin/GameTexture.cpp
        src/plugin/GameQueue.cpp
        src/plugin/DyeMenu.cpp
        src/plugin/DyeScripts.cpp
        src/plugin/Overlays.cpp
        src/plugin/OverlayScene.cpp
        src/plugin/Overrides.cpp
        src/plugin/OverrideScripts.cpp
        src/plugin/ExtraScripts.cpp
        src/plugin/Services.cpp
        src/plugin/Attachments.cpp
        src/plugin/Preview.cpp
        src/plugin/body/Engine.cpp
        src/plugin/body/OBodyPreview.cpp
        src/plugin/body/Partition.cpp
        src/plugin/body/Templates.cpp
        src/plugin/Resources.cpp
        src/plugin/body/Papyrus.cpp
        src/plugin/SkeletonRuntime.cpp
        src/plugin/Transforms.cpp
        src/plugin/TransformScene.cpp
        src/plugin/TransformScripts.cpp
        src/plugin/Bindings.cpp
        src/plugin/Camera.cpp
        src/plugin/PresetBrowser.cpp
        src/plugin/EditorTools.cpp
        src/plugin/PresetCapture.cpp
        src/plugin/PresetDetails.cpp
        src/plugin/Presets.cpp
        src/plugin/CharacterService.cpp
        src/plugin/Console.cpp
        src/plugin/Sliders.cpp)
    target_link_libraries(OpenRaceMenuBackend PRIVATE orm_core orm_graphics orm_diagnostics CommonLibSSE::CommonLibSSE nlohmann_json::nlohmann_json)
    target_link_options(OpenRaceMenuBackend PRIVATE "/MAP:${CMAKE_CURRENT_BINARY_DIR}/OpenRaceMenuBackend-${PROJECT_VERSION}.map")
    target_compile_options(OpenRaceMenuBackend PRIVATE /bigobj)
    target_precompile_headers(OpenRaceMenuBackend PRIVATE <RE/Skyrim.h> <SKSE/SKSE.h>)
    set(orm_plugin_version
        ORM_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        ORM_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        ORM_VERSION_PATCH=${PROJECT_VERSION_PATCH})
    target_compile_definitions(OpenRaceMenuBackend PRIVATE NOMINMAX ${orm_plugin_version})
    orm_warnings(OpenRaceMenuBackend)
    set(orm_bridges OpenRaceMenuNative)
    if(NOT ORM_SKYRIM_VR)
        list(APPEND orm_bridges FilenameBridge)
    endif()
    foreach(bridge IN LISTS orm_bridges)
        add_library(${bridge} SHARED src/companion/NativeBridge.cpp)
        target_link_libraries(${bridge} PRIVATE orm_core CommonLibSSE::CommonLibSSE)
        target_precompile_headers(${bridge} PRIVATE <RE/Skyrim.h> <SKSE/SKSE.h>)
        target_compile_definitions(${bridge} PRIVATE NOMINMAX ${orm_plugin_version})
        orm_warnings(${bridge})
    endforeach()
    # Only the combined installer's opt-in choices include this variant.
    # Keep it out of both the normal SKSE directory and the test search path.
    if(TARGET FilenameBridge)
        target_compile_definitions(FilenameBridge PRIVATE ORM_FILENAME_BRIDGE)
        set_target_properties(FilenameBridge PROPERTIES OUTPUT_NAME skee64
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/compat"
            ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/compat"
            PDB_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/compat")
    endif()
    install(TARGETS OpenRaceMenuNative RUNTIME DESTINATION SKSE/Plugins COMPONENT Mod)
    install(TARGETS OpenRaceMenuBackend RUNTIME DESTINATION SKSE/Plugins COMPONENT Mod)
    install(FILES config/OpenRaceMenuBackend.ini DESTINATION SKSE/Plugins COMPONENT Mod)

    if(BUILD_TESTING)
        # A separate client declares the extra TintMask v0 virtuals and
        # STL payloads without including the provider's layout definitions.
        # ItemData additionally checks both observer pointers against an
        # independent client using the original multiple-inheritance order.
        # BodyHost uses the unmodified OBody header, including the original
        # query and visitor declarations, across the same DLL boundary.
        foreach(api IN ITEMS Tint Item Body Overlay Override Transform Services Attachment)
            add_library(${api}Provider SHARED tests/${api}Provider.cpp)
            target_link_libraries(${api}Provider PRIVATE orm_core CommonLibSSE::CommonLibSSE)
            add_executable(${api}Host tests/${api}Host.cpp)
            target_link_libraries(${api}Host PRIVATE ${api}Provider CommonLibSSE::CommonLibSSE)
            target_include_directories(${api}Host PRIVATE include)
            foreach(target IN ITEMS ${api}Provider ${api}Host)
                target_compile_options(${target} PRIVATE /bigobj)
                orm_warnings(${target})
            endforeach()
            add_test(NAME ${api}Host COMMAND ${api}Host)
        endforeach()
        target_link_libraries(ServicesHost PRIVATE BodyProvider)
        # Test the real export and SDK discovery without initializing Skyrim.
        # Isolate the fixture's name, linker outputs and path from the mod.
        add_library(ClientProvider SHARED tests/ClientProvider.cpp src/plugin/DirectAPI.cpp)
        target_compile_definitions(ClientProvider PRIVATE ${orm_plugin_version})
        target_link_libraries(ClientProvider PRIVATE orm_core BodyProvider ServicesProvider CommonLibSSE::CommonLibSSE)
        set_target_properties(ClientProvider PROPERTIES OUTPUT_NAME OpenRaceMenuBackend
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/client-fixture"
            ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/client-fixture"
            PDB_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/client-fixture")
        add_executable(ClientHost tests/ClientHost.cpp)
        target_compile_definitions(ClientHost PRIVATE ${orm_plugin_version})
        target_include_directories(ClientHost PRIVATE include)
        target_link_libraries(ClientHost PRIVATE CommonLibSSE::CommonLibSSE)
        add_dependencies(ClientHost ClientProvider ${orm_bridges})
        foreach(target IN ITEMS ClientProvider ClientHost)
            target_compile_options(${target} PRIVATE /bigobj)
            orm_warnings(${target})
        endforeach()
        add_test(NAME ClientHost COMMAND ClientHost "$<TARGET_FILE:ClientProvider>")
        if(TARGET FilenameBridge)
            add_test(NAME ClientFilenameBridge COMMAND ClientHost "$<TARGET_FILE:ClientProvider>"
                "$<TARGET_FILE:FilenameBridge>" "$<TARGET_FILE:OpenRaceMenuNative>")
        endif()
        target_sources(TransformProvider PRIVATE src/plugin/Transforms.cpp)
        target_compile_definitions(TransformProvider PRIVATE NOMINMAX)
        # Also exercise a client which destroys an owning vector returned
        # by a provider sharing its runtime. Avoid linking static-CRT libraries
        # into this separate pair. No game or production DLL depends on it.
        add_library(BodySharedProvider SHARED tests/BodyProvider.cpp src/NativeAPI.cpp src/obm/Core.cpp)
        add_executable(BodySharedHost tests/BodyHost.cpp)
        target_link_libraries(BodySharedHost PRIVATE BodySharedProvider)
        foreach(target IN ITEMS BodySharedProvider BodySharedHost)
            target_include_directories(${target} PRIVATE include)
            set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
            orm_warnings(${target})
        endforeach()
        add_test(NAME BodySharedHost COMMAND BodySharedHost)
        set_tests_properties(BodyHost BodySharedHost OverlayHost OverrideHost TransformHost ServicesHost AttachmentHost PROPERTIES TIMEOUT 45)
        if(Python3_Interpreter_FOUND)
            add_test(NAME BodyReplay COMMAND "${Python3_EXECUTABLE}" -B
                "${PROJECT_SOURCE_DIR}/tests/BodyReplayTests.py" "$<TARGET_FILE:BodyHost>")
            add_test(NAME TransformReplay COMMAND "${Python3_EXECUTABLE}" -B
                "${PROJECT_SOURCE_DIR}/tests/TransformReplayTests.py" "$<TARGET_FILE:TransformHost>")
        endif()
        add_executable(TransformMathTests tests/TransformMathTests.cpp)
        target_link_libraries(TransformMathTests PRIVATE orm_core CommonLibSSE::CommonLibSSE)
        target_compile_options(TransformMathTests PRIVATE /bigobj)
        orm_warnings(TransformMathTests)
        add_test(NAME TransformMath COMMAND TransformMathTests)
        find_program(ORM_DUMPBIN dumpbin REQUIRED)
        add_test(NAME PluginExports COMMAND "${CMAKE_COMMAND}"
            "-DDUMPBIN=${ORM_DUMPBIN}" "-DDLL=$<TARGET_FILE:OpenRaceMenuBackend>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/CheckPlugin.cmake")
    endif()

    set(docdir "docs/${PROJECT_NAME}")
    include(src/companion/Frontend.cmake)
    if(BUILD_TESTING)
        target_include_directories(ClientHost PRIVATE "${native}/previews/include")
    endif()
    if(ORM_SKYRIM_1597 OR ORM_SKYRIM_VR)
        foreach(plugin IN ITEMS OpenRaceMenuBackend OpenRaceMenu ${orm_bridges})
            target_sources(${plugin} PRIVATE src/companion/LegacyQuery.cpp)
        endforeach()
    endif()
    add_library(orm_head STATIC src/graphics/HeadFiles.cpp src/graphics/HeadSkin.cpp src/graphics/NifMasks.cpp
        src/graphics/OverlayStyle.cpp src/graphics/SkeletonFile.cpp src/graphics/LegacySkin.cpp src/graphics/NifInput.cpp)
    target_link_libraries(orm_head PUBLIC orm_core PRIVATE nifly)
    orm_warnings(orm_head)
    target_link_libraries(OpenRaceMenuBackend PRIVATE orm_head)
    if(BUILD_TESTING)
        target_link_libraries(SculptViewTests PRIVATE orm_head Microsoft::DirectXTex)
        add_executable(HeadFilesTests tests/HeadFilesTests.cpp)
        target_link_libraries(HeadFilesTests PRIVATE orm_head nifly)
        orm_warnings(HeadFilesTests)
        add_test(NAME HeadFiles COMMAND HeadFilesTests)
        if(ORM_NODE_EXECUTABLE)
            add_executable(SculptInteropTests tests/SculptInteropTests.cpp)
            target_link_libraries(SculptInteropTests PRIVATE orm_head nlohmann_json::nlohmann_json)
            orm_warnings(SculptInteropTests)
            add_test(NAME SculptInterop COMMAND "${ORM_NODE_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/SculptInterop.js"
                "${openrm_frontend_SOURCE_DIR}/source/actionscript/OpenRaceMenu/openracemenu"
                "$<TARGET_FILE:SculptInteropTests>")
            add_executable(MenuInteropTests tests/MenuInteropTests.cpp)
            target_link_libraries(MenuInteropTests PRIVATE orm_head nlohmann_json::nlohmann_json)
            orm_warnings(MenuInteropTests)
            add_dependencies(MenuInteropTests HeadFilesTests)
            add_test(NAME MenuInterop COMMAND "${ORM_NODE_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/MenuInterop.js"
                "${openrm_frontend_SOURCE_DIR}/source/actionscript/OpenRaceMenu/openracemenu"
                "$<TARGET_FILE:MenuInteropTests>" "$<TARGET_FILE:HeadFilesTests>")
        endif()
        add_executable(SkeletonNifTests tests/SkeletonNifTests.cpp)
        target_link_libraries(SkeletonNifTests PRIVATE orm_head nifly)
        orm_warnings(SkeletonNifTests)
        add_test(NAME SkeletonNif COMMAND SkeletonNifTests)
    endif()
    include(src/companion/Papyrus.cmake)
    if(BUILD_TESTING)
        set(orm_loader_mode ${ORM_SKYRIM_1597})
        if(ORM_SKYRIM_VR)
            set(orm_loader_mode VR)
            add_test(NAME VRRuntime COMMAND "${Python3_EXECUTABLE}" -B
                "${PROJECT_SOURCE_DIR}/tests/VRRuntimeTests.py" "${native}/previews")
        endif()
        function(orm_loader_test target identity version)
            add_test(NAME Loader${target} COMMAND "${Python3_EXECUTABLE}" -B
                "${PROJECT_SOURCE_DIR}/tests/LoaderTests.py" "$<TARGET_FILE:${target}>"
                "${identity}" "${version}" "${orm_loader_mode}")
            set_tests_properties(Loader${target} PROPERTIES TIMEOUT 15)
        endfunction()
        orm_loader_test(OpenRaceMenuBackend OpenRaceMenuBackend "${PROJECT_VERSION}")
        orm_loader_test(OpenRaceMenuNative skee "${PROJECT_VERSION}")
        if(TARGET FilenameBridge)
            orm_loader_test(FilenameBridge skee "${PROJECT_VERSION}")
        endif()
        orm_loader_test(OpenRaceMenu OpenRaceMenu "${OPENRM_VERSION}")
        if(ORM_SKYRIM_1597)
            add_subdirectory(tools/sdk)
            orm_loader_test(ORMExample ORMExample 1.0.0)
        endif()
    endif()
    if(BUILD_TESTING)
        add_test(NAME BodyAssetCoverage COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/BodyAssetTests.py" "$<TARGET_FILE:MorphAssetCheck>")
        add_test(NAME RuntimeLibraries COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/RuntimeTests.py")
        add_test(NAME OverlayBytes COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/inspect_overlay.py" "$<TARGET_FILE:HeadFilesTests>")
        add_test(NAME OverlayLighting COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/inspect_lighting.py" "$<TARGET_FILE:HeadFilesTests>")
        add_test(NAME OverlayControllers COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/inspect_controllers.py" "$<TARGET_FILE:HeadFilesTests>")
        add_test(NAME ModelInput COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_model_input.py" --checker "$<TARGET_FILE:HeadFilesTests>")
        add_test(NAME FaceGenBytes COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/inspect_facegen.py" --self-test
            "$<TARGET_FILE:HeadFilesTests>" "$<TARGET_FILE:GraphicsTests>")
    endif()
    set(sculpt_seed "${CMAKE_CURRENT_BINARY_DIR}/ORMBackendSculpt.dds")
    set(empty_overlay "${CMAKE_CURRENT_BINARY_DIR}/ORMEmptyOverlay.dds")
    add_custom_command(OUTPUT "${sculpt_seed}" "${empty_overlay}"
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/sculpt_display.py" "${sculpt_seed}" "${empty_overlay}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/sculpt_display.py" VERBATIM)
    add_custom_target(SculptDisplay DEPENDS "${sculpt_seed}" "${empty_overlay}")
    add_dependencies(OpenRaceMenuBackend SculptDisplay)
    if(BUILD_TESTING)
        add_dependencies(SculptViewTests SculptDisplay)
        add_test(NAME SculptDisplay COMMAND SculptViewTests --display "${sculpt_seed}")
    endif()
    install(FILES "${sculpt_seed}" "${empty_overlay}" DESTINATION Textures/Interface/OpenRaceMenuBackend COMPONENT Mod)
    install(FILES "${tinyxml2_SOURCE_DIR}/LICENSE.txt" DESTINATION "${docdir}/tinyxml2" COMPONENT Mod)
    install(FILES README.md LICENSE THIRD_PARTY_NOTICES.md PARITY_MATRIX.md IMPLEMENTATION_PROGRESS.md
        KNOWN_ISSUES.md RUNTIME_TESTS.md CONFIGURATION.md CHANGELOG.md RELEASE_NOTES.md VR.md DESTINATION "${docdir}" COMPONENT Mod)
    install(FILES tools/DDNG.md DESTINATION "${docdir}/tools" COMPONENT Mod)
    install(FILES "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT" DESTINATION "${docdir}/nlohmann_json" COMPONENT Mod)
    install(FILES "${commonlibsse_SOURCE_DIR}/COPYING" "${commonlibsse_SOURCE_DIR}/EXCEPTIONS.md"
        "${commonlibsse_SOURCE_DIR}/licenses/LICENSE-MIT"
        DESTINATION "${docdir}/CommonLibSSE-NG" COMPONENT Mod)
    foreach(dep IN ITEMS directxmath directxtk directxtex fmt glaze rapidcsv spdlog)
        install(FILES "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/${dep}/copyright"
            DESTINATION "${docdir}/${dep}" COMPONENT Mod)
    endforeach()

    set(CPACK_GENERATOR ZIP)
    set(CPACK_PACKAGE_DIRECTORY "${orm_candidates}")
    set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}")
    if(ORM_SKYRIM_VR)
        string(APPEND CPACK_PACKAGE_FILE_NAME "-vr-1.4.15-experimental")
    elseif(ORM_SKYRIM_1597)
        string(APPEND CPACK_PACKAGE_FILE_NAME "-se-1.5.97")
    endif()
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
    set(CPACK_COMPONENTS_ALL Mod)
    set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
    include(CPack)
endif()
