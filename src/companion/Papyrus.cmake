find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
set(ORM_CAPRICA "" CACHE FILEPATH "An existing Caprica 0.3.0 compiler")
if(NOT ORM_CAPRICA)
    FetchContent_Declare(caprica
        URL https://github.com/Orvid/Caprica/releases/download/v0.3.0/Caprica.v0.3.0.7z
        URL_HASH SHA256=0037e54cf3a1021e976278d9a637e8ae541aaf9ebeb8d274b6c2cfe32f4ee559
        SOURCE_SUBDIR compiler-only)
    FetchContent_MakeAvailable(caprica)
    set(ORM_CAPRICA "${caprica_SOURCE_DIR}/Caprica.exe")
endif()
file(GLOB dependencies CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/scripts/imports/*.psc"
    "${PROJECT_SOURCE_DIR}/scripts/*.psc")
file(GLOB_RECURSE native_bindings CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/plugin/*.cpp")
set(pex)
foreach(script IN ITEMS RaceMenuBase RaceMenuLoad RaceMenu RaceMenuPlugin NiOverride CharGen)
    list(APPEND pex "${PROJECT_BINARY_DIR}/scripts/${script}.pex")
endforeach()
add_custom_command(OUTPUT ${pex}
    COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tools/papyrus.py"
        --caprica "${ORM_CAPRICA}" --source "${PROJECT_SOURCE_DIR}/scripts" --out "${PROJECT_BINARY_DIR}/scripts"
    DEPENDS ${dependencies} ${native_bindings} scripts/flags.flg tools/papyrus.py "${ORM_CAPRICA}"
    VERBATIM)
add_custom_target(compile_papyrus ALL DEPENDS ${pex})
install(FILES ${pex} DESTINATION Scripts COMPONENT Mod)
install(DIRECTORY scripts/ DESTINATION Source/Scripts COMPONENT Mod FILES_MATCHING PATTERN "*.psc"
    PATTERN "imports" EXCLUDE)

# Only profiles with hard dependencies or saved quests need these two slots.
set(master_archive "${orm_candidates}/${PROJECT_NAME}-${PROJECT_VERSION}-masters.zip")
add_custom_command(OUTPUT "${master_archive}"
    COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tools/masters.py" "${master_archive}"
    DEPENDS tools/masters.py tools/MASTERS.md LICENSE VERBATIM)
add_custom_target(compatibility_masters ALL DEPENDS "${master_archive}")
if(BUILD_TESTING)
    add_test(NAME PapyrusContracts COMMAND "${Python3_EXECUTABLE}" -B
        "${PROJECT_SOURCE_DIR}/tests/PapyrusTests.py" "${PROJECT_BINARY_DIR}/scripts")
    add_test(NAME AddonClients COMMAND "${Python3_EXECUTABLE}" -B
        "${PROJECT_SOURCE_DIR}/tests/AddonTests.py" "${ORM_CAPRICA}"
        "${PROJECT_BINARY_DIR}" "$<TARGET_FILE:NativeAPITests>")
    add_test(NAME DDNGProbe COMMAND "${Python3_EXECUTABLE}" -B
        "${PROJECT_SOURCE_DIR}/tests/DDNGTests.py" "${ORM_CAPRICA}" "${PROJECT_BINARY_DIR}")
    add_test(NAME CompatibilityMasters COMMAND "${Python3_EXECUTABLE}" -B
        "${PROJECT_SOURCE_DIR}/tests/MastersTests.py" "${PROJECT_BINARY_DIR}/scripts")
    add_test(NAME MasterClients COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tests/MasterClientTests.py")
    add_test(NAME InstallCheck COMMAND "${Python3_EXECUTABLE}" -B "${PROJECT_SOURCE_DIR}/tests/InstallTests.py")
endif()
