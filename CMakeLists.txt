cmake_minimum_required(VERSION 3.20)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target")
endif()

project(MikuMikuWorld VERSION 4.5.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB_RECURSE MIKUMIKUWORLD_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/*.cpp"
)

list(APPEND MIKUMIKUWORLD_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/glad/src/glad.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/stb_vorbis/stb_vorbis.c"
)

if(EMSCRIPTEN)
    # Web build: WebGL 2 through Emscripten's GLFW port. Audio uses Web Audio, 2DMV is disabled; MP4 export uses WebCodecs.
    list(REMOVE_ITEM MIKUMIKUWORLD_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/Depends/glad/src/glad.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/Depends/stb_vorbis/stb_vorbis.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Audio/AudioManager.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Audio/Sound.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/PreviewExporter.cpp"
    )
    list(APPEND MIKUMIKUWORLD_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Audio/WebAudioStub.cpp"
    )
endif()

add_executable(MikuMikuWorld ${MIKUMIKUWORLD_SOURCES})

target_include_directories(MikuMikuWorld PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/DirectXMath-master/Inc"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/stb_image"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/json"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/stb_vorbis"
)

if(NOT EMSCRIPTEN)
target_include_directories(MikuMikuWorld PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/glad/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/GLFW/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/miniaudio"
    "${CMAKE_CURRENT_SOURCE_DIR}/Depends/zlib/include"
)
endif()

target_compile_definitions(MikuMikuWorld PRIVATE
    MIKUMIKUWORLD_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    target_compile_definitions(MikuMikuWorld PRIVATE
        _CRT_SECURE_NO_WARNINGS
        _ENABLE_EXTENDED_ALIGNED_STORAGE
    )
else()
    target_compile_options(MikuMikuWorld PRIVATE
        -Wno-deprecated-declarations
        -Wno-unknown-pragmas
    )
endif()

if(APPLE)
    enable_language(OBJC)
    enable_language(OBJCXX)
    set(MAC_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/mmw_icon.icns")

    set_target_properties(MikuMikuWorld PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "MikuMikuWorld"
        MACOSX_BUNDLE_ICON_FILE "mmw_icon.icns"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.crash5band.MikuMikuWorld"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
    )

    target_sources(MikuMikuWorld PRIVATE ${MAC_APP_ICON})
    set_source_files_properties(${MAC_APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

    set_source_files_properties(
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/main.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/File.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/IO.cpp"
        PROPERTIES LANGUAGE OBJCXX
    )

    target_compile_definitions(MikuMikuWorld PRIVATE
        GL_SILENCE_DEPRECATION
    )

    find_package(OpenGL REQUIRED)
    find_package(ZLIB REQUIRED)
    find_package(glfw3 QUIET)

    if(NOT TARGET glfw)
        include(FetchContent)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG 3.4
        )
        FetchContent_MakeAvailable(glfw)
    endif()

    target_link_libraries(MikuMikuWorld PRIVATE
        glfw
        OpenGL::GL
        ZLIB::ZLIB
        "-framework AppKit"
        "-framework Cocoa"
        "-framework IOKit"
        "-framework CoreVideo"
    )
elseif(EMSCRIPTEN)
    # Platform/Emscripten/include comes first: it holds the WebGL 2 <glad/glad.h> and miniaudio stubs.
    target_include_directories(MikuMikuWorld BEFORE PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/include"
    )

    # ImGui's OpenGL 3 backend needs to know it talks to GLES 3 (WebGL 2).
    # DirectXMath has no wasm SIMD path; its built-in scalar fallback works on any target.
    target_compile_definitions(MikuMikuWorld PRIVATE
        IMGUI_IMPL_OPENGL_ES3
        _XM_NO_INTRINSICS_
    )
    # DirectXMath's scalar fallback uses size_t without including a header that defines it.
    target_compile_options(MikuMikuWorld PRIVATE -fexceptions -sUSE_ZLIB=1 "SHELL:-include stddef.h")

    target_link_options(MikuMikuWorld PRIVATE
        -fexceptions
        -sUSE_GLFW=3
        -sMIN_WEBGL_VERSION=2
        -sMAX_WEBGL_VERSION=2
        -sUSE_ZLIB=1
        -sALLOW_MEMORY_GROWTH=1
        -sSTACK_SIZE=1048576
        -sFORCE_FILESYSTEM=1
        -sASYNCIFY
        -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,FS,HEAPU8
        "--shell-file" "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/shell.html"
        "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/res@/res"
    )

    set_target_properties(MikuMikuWorld PROPERTIES SUFFIX ".html")
    set(MMW_WEB_SCRIPTS
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/mmw_keys.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/mmw_files.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/mmw_touch.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/mmw_webcodecs.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/mmw_audio.js"
    )
    set_property(TARGET MikuMikuWorld APPEND PROPERTY LINK_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/Platform/Emscripten/shell.html;${MMW_WEB_SCRIPTS}")
    add_custom_command(TARGET MikuMikuWorld POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MMW_WEB_SCRIPTS} "$<TARGET_FILE_DIR:MikuMikuWorld>"
    )
elseif(WIN32)
    target_link_libraries(MikuMikuWorld PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Depends/GLFW/lib/glfw3.lib"
        "${CMAKE_CURRENT_SOURCE_DIR}/Depends/zlib/lib/zlibstatic.lib"
        opengl32
        Version
        Dwmapi
        winhttp
    )

    # Build as a Windows GUI app so that no console window opens on launch.
    set_target_properties(MikuMikuWorld PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC)
        target_link_options(MikuMikuWorld PRIVATE /ENTRY:mainCRTStartup)
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/lib/avcodec.lib")
        target_include_directories(MikuMikuWorld PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/include"
        )
        target_link_libraries(MikuMikuWorld PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/lib/avcodec.lib"
            "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/lib/avformat.lib"
            "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/lib/avutil.lib"
            "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/lib/swscale.lib"
        )
        add_custom_command(TARGET MikuMikuWorld POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/Depends/ffmpeg/dll"
                "$<TARGET_FILE_DIR:MikuMikuWorld>"
        )
    endif()
endif()

add_custom_command(TARGET MikuMikuWorld POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/MikuMikuWorld/res"
        "$<TARGET_FILE_DIR:MikuMikuWorld>/res"
)

if(APPLE)
    add_custom_command(TARGET MikuMikuWorld POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -f
            "$<TARGET_FILE_DIR:MikuMikuWorld>/app_config.json"
            "$<TARGET_FILE_DIR:MikuMikuWorld>/imgui_config.ini"
        COMMAND ${CMAKE_COMMAND} -E remove_directory "$<TARGET_FILE_DIR:MikuMikuWorld>/library"
        COMMAND /usr/bin/codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:MikuMikuWorld>"
        VERBATIM
    )
endif()
