include(FetchContent)
set(RUB3EQ_SDK_ROOT "" CACHE PATH "Existing VST3 SDK v3.8.0_build_66 checkout")
if(NOT RUB3EQ_SDK_ROOT)
    FetchContent_Declare(vst3sdk
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG 9fad9770f2ae8542ab1a548a68c1ad1ac690abe0
        GIT_SUBMODULES base cmake pluginterfaces public.sdk
        GIT_SUBMODULES_RECURSE FALSE)
    FetchContent_GetProperties(vst3sdk)
    if(NOT vst3sdk_POPULATED)
        FetchContent_Populate(vst3sdk)
    endif()
    set(RUB3EQ_SDK_ROOT "${vst3sdk_SOURCE_DIR}")
endif()
set(plugin_sources src/plugin/Rub3EQ.cpp src/plugin/Entry.cpp src/ui/Editor.cpp
    "${RUB3EQ_SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")
if(MSVC)
    set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
    set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
    set(SMTG_CREATE_BUNDLE_FOR_WINDOWS ON CACHE BOOL "" FORCE)
    set(SMTG_RUN_VST_VALIDATOR ON CACHE BOOL "" FORCE)
    set(SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)
    add_subdirectory("${RUB3EQ_SDK_ROOT}" "${CMAKE_BINARY_DIR}/vst3sdk" EXCLUDE_FROM_ALL)
    set(public_sdk_SOURCE_DIR "${RUB3EQ_SDK_ROOT}/public.sdk")
    smtg_add_vst3plugin(RUB3EQ ${plugin_sources})
    target_link_libraries(RUB3EQ PRIVATE sdk)
else()
    # Portable cross-build path; CI uses the SDK's official MSVC build and validator.
    set(sdk_relative
        base/source/baseiids.cpp base/source/fbuffer.cpp base/source/fdebug.cpp
        base/source/fobject.cpp base/source/fstreamer.cpp base/source/fstring.cpp
        base/source/timer.cpp base/source/updatehandler.cpp base/thread/source/flock.cpp
        pluginterfaces/base/conststringtable.cpp pluginterfaces/base/coreiids.cpp
        pluginterfaces/base/funknown.cpp pluginterfaces/base/ustring.cpp
        public.sdk/source/common/commoniids.cpp public.sdk/source/common/pluginview.cpp
        public.sdk/source/main/pluginfactory.cpp public.sdk/source/main/moduleinit.cpp
        public.sdk/source/vst/vstbus.cpp public.sdk/source/vst/vstcomponentbase.cpp
        public.sdk/source/vst/vsteditcontroller.cpp public.sdk/source/vst/vstinitiids.cpp
        public.sdk/source/vst/vstparameters.cpp)
    set(sdk_sources)
    foreach(source IN LISTS sdk_relative)
        list(APPEND sdk_sources "${RUB3EQ_SDK_ROOT}/${source}")
    endforeach()
    add_library(rub3eq_sdk STATIC ${sdk_sources})
    target_include_directories(rub3eq_sdk PUBLIC "${RUB3EQ_SDK_ROOT}")
    target_compile_definitions(rub3eq_sdk PUBLIC RELEASE=1 _M_AMD64=100 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(rub3eq_sdk PRIVATE -Wno-multichar)
    add_library(RUB3EQ MODULE ${plugin_sources}
        "${RUB3EQ_SDK_ROOT}/public.sdk/source/main/dllmain.cpp" src/plugin/exports.def)
    target_link_libraries(RUB3EQ PRIVATE rub3eq_sdk)
    target_link_options(RUB3EQ PRIVATE -static -static-libgcc -static-libstdc++)
    set_target_properties(RUB3EQ PROPERTIES PREFIX "" SUFFIX ".vst3"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/VST3/RUB3EQ.vst3/Contents/x86_64-win")
endif()
target_include_directories(RUB3EQ PRIVATE src "${RUB3EQ_SDK_ROOT}")
target_compile_definitions(RUB3EQ PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    PROJECT_INCLUDES_VSTEDITCONTROLLER=1)
target_link_libraries(RUB3EQ PRIVATE rub3eq_dsp gdiplus user32 gdi32 comctl32 comdlg32
    shell32 shlwapi ole32 uuid winmm advapi32)
if(MSVC)
    target_compile_options(RUB3EQ PRIVATE /W4 /utf-8 /permissive- /fp:precise)
endif()
add_executable(rub3eq_host_smoke tests/HostSmoke.cpp)
if(MINGW)
    target_sources(rub3eq_host_smoke PRIVATE "${RUB3EQ_SDK_ROOT}/public.sdk/source/vst/hosting/parameterchanges.cpp")
endif()
target_include_directories(rub3eq_host_smoke PRIVATE "${RUB3EQ_SDK_ROOT}")
target_link_libraries(rub3eq_host_smoke PRIVATE
    $<IF:$<BOOL:${MSVC}>,sdk_hosting,rub3eq_sdk> gdiplus ole32 user32 gdi32 uuid)
target_compile_definitions(rub3eq_host_smoke PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MINGW)
    target_link_options(rub3eq_host_smoke PRIVATE -static -static-libgcc -static-libstdc++)
endif()
