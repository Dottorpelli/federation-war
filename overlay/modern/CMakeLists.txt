cmake_minimum_required(VERSION 3.24)
project(FWRenderer LANGUAGES CXX)
# Standalone Win32 client built for the actual cross-architecture IPC test.
if(FW_CHECK_CLIENT32)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
        message(FATAL_ERROR "The scene transport test must target Win32")
    endif()
    add_executable(fw_client32 client_test.cpp)
    target_compile_features(fw_client32 PRIVATE cxx_std_20)
    target_compile_definitions(fw_client32 PRIVATE FW_TRANSPORT_TEST=1 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(fw_client32 PRIVATE /W4 /WX /utf-8 /permissive-)
    return()
endif()
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The companion is a Windows x64 target. The game client still builds Win32.")
endif()
add_executable(fw_renderer renderer.cpp)
add_executable(fw_renderer_transport client_test.cpp)
set_target_properties(fw_renderer PROPERTIES OUTPUT_NAME "FW-Renderer"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/run/$<CONFIG>/FederationWar/Renderer")
set_target_properties(fw_renderer_transport PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/run/$<CONFIG>")
foreach(target IN ITEMS fw_renderer fw_renderer_transport)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive-)
endforeach()
target_compile_definitions(fw_renderer_transport PRIVATE FW_TRANSPORT_TEST=1)
target_link_libraries(fw_renderer PRIVATE d3d11 d3dcompiler dxgi windowscodecs ole32 user32)
include(ngx.cmake)
add_custom_target(fw_renderer_check
    COMMAND "$<TARGET_FILE:fw_renderer>" --self-test
    COMMAND "$<TARGET_FILE:fw_renderer_transport>"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:fw_renderer_transport>"
    DEPENDS fw_renderer fw_renderer_transport VERBATIM)
if(CMAKE_GENERATOR MATCHES "Visual Studio")
    add_custom_target(fw_check_cross_arch
        COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_SOURCE_DIR}" -B "${CMAKE_CURRENT_BINARY_DIR}/client32"
                -G "${CMAKE_GENERATOR}" -A Win32 -DFW_CHECK_CLIENT32=ON
        COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_CURRENT_BINARY_DIR}/client32" --config $<CONFIG> --target fw_client32
        COMMAND "${CMAKE_CURRENT_BINARY_DIR}/client32/$<CONFIG>/fw_client32.exe"
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:fw_renderer_transport>"
        DEPENDS fw_renderer fw_renderer_transport VERBATIM)
    add_dependencies(fw_renderer_check fw_check_cross_arch)
endif()
# Keep the companion separate from the stable 32-bit updater payload.
# Qualify it alongside the other x64 D3D11 reference programs.
if(FW_ENABLE_NGX AND DEFINED FW_RENDERER_KIT)
    add_custom_target(fw_renderer_kit
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${FW_RENDERER_KIT}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:fw_renderer>"
            "$<TARGET_FILE_DIR:fw_renderer>/nvngx_dlss.dll"
            "$<TARGET_FILE_DIR:fw_renderer>/NVIDIA-DLSS-LICENSE.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE.txt" "${FW_RENDERER_KIT}/"
        DEPENDS fw_renderer_check VERBATIM)
endif()
