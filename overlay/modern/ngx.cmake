# Include after add_executable(fw_renderer ...). WARP-only builds can configure
# with -DFW_ENABLE_NGX=OFF and require neither Git nor the NVIDIA SDK.
option(FW_ENABLE_NGX "Enable NVIDIA DLSS Super Resolution in the x64 renderer" ON)
target_sources(fw_renderer PRIVATE "${CMAKE_CURRENT_LIST_DIR}/ngx_backend.cpp")
if(NOT FW_ENABLE_NGX)
    return()
endif()
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "ARM" OR CMAKE_GENERATOR_PLATFORM MATCHES "ARM")
    message(FATAL_ERROR "The NVIDIA NGX backend requires a Windows MSVC x64 target")
endif()

# NVIDIA DLSS 310.9.16. Download only the files used here, no samples, debug
# runtimes, submodules or driver installers. Verify each pinned Git object
# before use, including local cache hits. Keep SDK sources out of the package.
find_package(Git REQUIRED)
set(_ngx_revision "9981c6350dc58c0ce21f024fd65e31e851c31689")
set(_ngx_root "${CMAKE_CURRENT_BINARY_DIR}/_deps/ngx-${_ngx_revision}")

function(fw_ngx_fetch path blob)
    set(file "${_ngx_root}/${path}")
    if(NOT EXISTS "${file}")
        get_filename_component(folder "${file}" DIRECTORY)
        file(MAKE_DIRECTORY "${folder}")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/NVIDIA/DLSS/${_ngx_revision}/${path}"
            "${file}.part" TLS_VERIFY ON STATUS status TIMEOUT 240)
        list(GET status 0 result)
        if(NOT result EQUAL 0)
            file(REMOVE "${file}.part")
            message(FATAL_ERROR "NVIDIA SDK download failed for ${path} (${status})")
        endif()
        file(RENAME "${file}.part" "${file}")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" hash-object --no-filters -- "${file}"
                    RESULT_VARIABLE result OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT result EQUAL 0 OR NOT actual STREQUAL blob)
        file(REMOVE "${file}")
        message(FATAL_ERROR "Unexpected NVIDIA SDK file ${path} (expected ${blob}, got ${actual})")
    endif()
endfunction()

fw_ngx_fetch(include/nvsdk_ngx.h              ae6b49174049eed69cc377b2fffd3c901651f764)
fw_ngx_fetch(include/nvsdk_ngx_defs.h         807fa2475e90214f6846b9b4840be92e7bd66b5b)
fw_ngx_fetch(include/nvsdk_ngx_params.h       014d9f4adec600ea3677947b7f98258da9f9c7fc)
fw_ngx_fetch(include/nvsdk_ngx_helpers.h      e6a0f2581e1586240821afa7523a65a75654e847)
fw_ngx_fetch(include/nvsdk_ngx_helpers_d3d.h  664f99d95d3f8375304dc558ec601a66635ade7b)
fw_ngx_fetch(include/nvsdk_ngx_helpers_cuda.h 251ba9d5fcf0800bbc3fbb5e8870c61739c6d98a)
fw_ngx_fetch(LICENSE.txt                      80756566d773cdac55179c5ae16c4495df7f73b5)
fw_ngx_fetch(lib/Windows_x86_64/x64/nvsdk_ngx_d.lib 0ce76bb837102e2c695e89eb1a3d3317811feadf)
fw_ngx_fetch(lib/Windows_x86_64/rel/nvngx_dlss.dll  23c4672e4a31ef303e8f98ff4f0d146bd1718ccf)

# nvsdk_ngx_d.lib is the release dynamic-CRT (/MD) NGX library.
set_property(TARGET fw_renderer PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
target_compile_definitions(fw_renderer PRIVATE FW_ENABLE_NGX=1)
target_include_directories(fw_renderer SYSTEM PRIVATE "${_ngx_root}/include")
target_link_libraries(fw_renderer PRIVATE "${_ngx_root}/lib/Windows_x86_64/x64/nvsdk_ngx_d.lib")
add_custom_command(TARGET fw_renderer POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${_ngx_root}/lib/Windows_x86_64/rel/nvngx_dlss.dll" "$<TARGET_FILE_DIR:fw_renderer>/nvngx_dlss.dll"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${_ngx_root}/LICENSE.txt" "$<TARGET_FILE_DIR:fw_renderer>/NVIDIA-DLSS-LICENSE.txt"
    VERBATIM)
