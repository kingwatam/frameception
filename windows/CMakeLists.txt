cmake_minimum_required(VERSION 3.20)
project(frameception_preview LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "The capture preview requires Windows.")
endif()

add_executable(frameception_preview preview.cpp window_picker.cpp motion_doubler.cpp svp_probe.cpp)
target_compile_features(frameception_preview PRIVATE cxx_std_17)
target_compile_definitions(frameception_preview PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _WIN32_WINNT=0x0A00)
target_link_libraries(frameception_preview PRIVATE d3d11 dxgi windowsapp user32 gdi32)

# C++/WinRT projection headers are part of a suitable Windows SDK. Explicitly
# add their location when the SDK environment is available.
if(DEFINED ENV{WindowsSdkDir})
    file(TO_CMAKE_PATH "$ENV{WindowsSdkDir}" sdk_root)
    if(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION)
        set(sdk_version "${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}")
    elseif(DEFINED ENV{WindowsSDKVersion})
        file(TO_CMAKE_PATH "$ENV{WindowsSDKVersion}" sdk_version)
    endif()
    if(sdk_version)
        target_include_directories(frameception_preview PRIVATE
            "${sdk_root}/Include/${sdk_version}/cppwinrt")
    endif()
endif()

if(MSVC)
    target_compile_options(frameception_preview PRIVATE /W4 /EHsc /permissive-)
endif()
