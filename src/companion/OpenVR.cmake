# CommonLib's ZIP omits its OpenVR submodule. Resolve the pinned SDK in the
# VR build folder so no changes are needed in a shared desktop source tree.
set(orm_openvr "${CMAKE_CURRENT_BINARY_DIR}/openvr")
function(orm_vr_file path sha)
    file(DOWNLOAD
        "https://raw.githubusercontent.com/ValveSoftware/openvr/60eb187801956ad277f1cae6680e3a410ee0873b/${path}"
        "${orm_openvr}/${path}" EXPECTED_HASH "SHA256=${sha}" TLS_VERIFY ON TIMEOUT 90)
endfunction()
orm_vr_file(headers/openvr.h 0ffc25d09ddb50c78a56f15cc48fc724c55d1f4d06fd2ca009c9f985158e7f8c)
orm_vr_file(lib/win64/openvr_api.lib b92394fb290d9a99cae64af5ef5a71bf723dea4640f513acb9e43eeaa86cbcf5)
orm_vr_file(LICENSE f56ff606104d4ef18e617921a75c73ad73b5a1a1d70c69590c29de16919e04ad)
target_include_directories(CommonLibSSE SYSTEM BEFORE PUBLIC "$<BUILD_INTERFACE:${orm_openvr}/headers>")
foreach(prop IN ITEMS LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(libs CommonLibSSE ${prop})
    string(REPLACE "${commonlibsse_SOURCE_DIR}/extern/openvr/lib/win64/openvr_api.lib"
        "${orm_openvr}/lib/win64/openvr_api.lib" libs "${libs}")
    if(NOT libs MATCHES "openvr/lib/win64/openvr_api.lib")
        message(FATAL_ERROR "CommonLib OpenVR link contract changed")
    endif()
    set_property(TARGET CommonLibSSE PROPERTY ${prop} "${libs}")
endforeach()
install(FILES "${orm_openvr}/LICENSE" DESTINATION "docs/${PROJECT_NAME}/OpenVR" COMPONENT Mod)
