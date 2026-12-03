cmake_minimum_required(VERSION 3.24)
project(AssaultCubeModern LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 CONFIG REQUIRED)
find_package(SDL2_image CONFIG REQUIRED)
find_package(OpenAL CONFIG REQUIRED)
find_package(unofficial-enet CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Vorbis CONFIG REQUIRED)
find_package(JPEG REQUIRED)
find_package(OpenGL REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_path(CGLTF_INCLUDE_DIRS "cgltf.h" REQUIRED)

set(AC_CLIENT_SOURCES
    source/src/audiomanager.cpp
    source/src/autodownload.cpp
    source/src/client.cpp
    source/src/clientgame.cpp
    source/src/clients2c.cpp
    source/src/command.cpp
    source/src/console.cpp
    source/src/crypto.cpp
    source/src/devui.cpp
    source/src/docs.cpp
    source/src/editing.cpp
    source/src/entities.cpp
    source/src/gltf_viewmodel.cpp
    source/src/gunplay.cpp
    source/src/http.cpp
    source/src/log.cpp
    source/src/main.cpp
    source/src/menus.cpp
    source/src/modern_ui.cpp
    source/src/oggstream.cpp
    source/src/openal.cpp
    source/src/packetqueue.cpp
    source/src/perf.cpp
    source/src/physics.cpp
    source/src/postfx.cpp
    source/src/protocol.cpp
    source/src/rendercubes.cpp
    source/src/rendergl.cpp
    source/src/renderhud.cpp
    source/src/rendermodel.cpp
    source/src/renderparticles.cpp
    source/src/rendertext.cpp
    source/src/rndmap.cpp
    source/src/scoreboard.cpp
    source/src/server.cpp
    source/src/serverbrowser.cpp
    source/src/serverms.cpp
    source/src/shadow.cpp
    source/src/soundlocation.cpp
    source/src/soundscheduler.cpp
    source/src/stream.cpp
    source/src/texture.cpp
    source/src/tools.cpp
    source/src/water.cpp
    source/src/weapon.cpp
    source/src/weapon_variants.cpp
    source/src/world.cpp
    source/src/world_shader.cpp
    source/src/worldio.cpp
    source/src/worldlight.cpp
    source/src/worldocull.cpp
    source/src/worldrender.cpp
    source/src/zip.cpp
    source/src/bot/ac_bot.cpp
    source/src/bot/ac_bot_ai.cpp
    source/src/bot/bot.cpp
    source/src/bot/bot_ai.cpp
    source/src/bot/bot_util.cpp
    source/src/bot/bot_waypoint.cpp
    source/src/bot/botmanager.cpp
    source/third_party/imgui/imgui_impl_sdl2.cpp
)

if(WIN32)
    list(APPEND AC_CLIENT_SOURCES source/vcpp/assaultcube.rc)
endif()

add_executable(ac_client WIN32 ${AC_CLIENT_SOURCES})

target_precompile_headers(ac_client PRIVATE source/src/cube.h)
set_source_files_properties(
    source/src/perf.cpp
    source/src/devui.cpp
    source/src/postfx.cpp
    source/src/world_shader.cpp
    source/src/gltf_viewmodel.cpp
    source/src/modern_ui.cpp
    source/third_party/imgui/imgui_impl_sdl2.cpp
    PROPERTIES SKIP_PRECOMPILE_HEADERS ON
)

target_include_directories(ac_client PRIVATE
    source/src
    source/src/bot
    source/third_party/imgui
    ${CGLTF_INCLUDE_DIRS}
)

target_link_libraries(ac_client PRIVATE
    $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
    $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    $<IF:$<TARGET_EXISTS:SDL2_image::SDL2_image>,SDL2_image::SDL2_image,SDL2_image::SDL2_image-static>
    OpenAL::OpenAL
    unofficial::enet::enet
    ZLIB::ZLIB
    Vorbis::vorbisfile
    Vorbis::vorbis
    JPEG::JPEG
    OpenGL::GL
    glad::glad
    imgui::imgui
)

if(WIN32)
    target_compile_definitions(ac_client PRIVATE WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(ac_client PRIVATE ws2_32 winmm dbghelp)
endif()

if(MSVC)
    target_compile_options(ac_client PRIVATE /W3 /fp:fast /MP)
    target_compile_definitions(ac_client PRIVATE $<$<CONFIG:Debug>:ENET_DEBUG>)
endif()

set_target_properties(ac_client PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
)

# Dedicated server target
set(AC_SERVER_SOURCES
    source/src/crypto.cpp
    source/src/log.cpp
    source/src/protocol.cpp
    source/src/serverms.cpp
    source/src/server.cpp
    source/src/stream.cpp
    source/src/tools.cpp
    source/src/wizard.cpp
)

add_executable(ac_server ${AC_SERVER_SOURCES})

target_include_directories(ac_server PRIVATE source/src)

target_link_libraries(ac_server PRIVATE
    $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    unofficial::enet::enet
    ZLIB::ZLIB
)

if(WIN32)
    target_compile_definitions(ac_server PRIVATE WIN32 _CONSOLE STANDALONE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(ac_server PRIVATE ws2_32 winmm dbghelp)
endif()

if(MSVC)
    target_compile_options(ac_server PRIVATE /W3 /MP)
endif()

set_target_properties(ac_server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_CURRENT_SOURCE_DIR}/bin_win64"
)

if(WIN32)
    add_custom_command(TARGET ac_client POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:ac_client>
            $<TARGET_FILE_DIR:ac_client>
        COMMAND_EXPAND_LISTS
        COMMENT "Copying runtime DLLs for ac_client"
    )
endif()
