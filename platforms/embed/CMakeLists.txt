# ONScripter embedded in a host app: a static library with ons_embed.h's interface (and a
# Mac test program). SDL2 and add-ons come from build-deps.sh.
#   cmake -S platforms/embed -B out/macos -G Ninja && cmake --build out/macos
#   cmake -S platforms/embed -B out/ios -G Ninja -DCMAKE_SYSTEM_NAME=iOS ...
cmake_minimum_required(VERSION 3.16)
project(ons_embed CXX C)
set(CMAKE_CXX_STANDARD 17)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(PLATFORM ios)
else()
    set(PLATFORM macos)
endif()
set(DEPS ${ROOT}/thirdparty/out/${PLATFORM})
set(ONS ${ROOT}/src/onsyuri)
set(ONS_CODE
    AnimationInfo.cpp coding2utf16.cpp DirectReader.cpp DirtyRect.cpp
    FontInfo.cpp gbk2utf16.cpp NsaReader.cpp ONScripter.cpp
    ONScripter_animation.cpp ONScripter_command.cpp ONScripter_effect.cpp
    ONScripter_effect_breakup.cpp ONScripter_event.cpp ONScripter_file.cpp
    ONScripter_file2.cpp ONScripter_image.cpp ONScripter_lut.cpp
    ONScripter_rmenu.cpp ONScripter_sound.cpp ONScripter_text.cpp
    Parallel.cpp resize_image.cpp SarReader.cpp ScriptHandler.cpp
    ScriptParser.cpp ScriptParser_command.cpp sjis2utf16.cpp
    builtin_dll/layer_oldmovie.cpp builtin_dll/layer_snow.cpp
    builtin_dll/ONScripter_effect_cascade.cpp builtin_dll/ONScripter_effect_trig.cpp)
list(TRANSFORM ONS_CODE PREPEND ${ONS}/)
# Lua (NScripter's NSLua scripts).
set(LUA ${ROOT}/thirdparty/src/lua-5.4.7/src)
file(GLOB LUA_CODE ${LUA}/*.c)
list(REMOVE_ITEM LUA_CODE ${LUA}/lua.c ${LUA}/luac.c)
list(APPEND ONS_CODE ${ONS}/LUAHandler.cpp)
add_library(ons_embed STATIC ${ONS_CODE} EmbedHost.cpp ${LUA_CODE})
set_source_files_properties(${LUA_CODE} PROPERTIES COMPILE_OPTIONS "-w;-fexceptions"
    COMPILE_DEFINITIONS "$<IF:$<STREQUAL:${PLATFORM},ios>,LUA_USE_IOS,LUA_USE_MACOSX>")
target_include_directories(ons_embed PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${ONS} ${DEPS}/include/SDL2 ${DEPS}/include ${LUA})
target_compile_definitions(ons_embed PRIVATE ONS_EMBED USE_BUILTIN_LAYER_EFFECTS ENABLE_1BYTE_CHAR USE_LUA UTF8_FILESYSTEM)
target_compile_options(ons_embed PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-include ${ONS}/ons_embed_hooks.h>
    -Wno-deprecated-declarations -Wno-invalid-source-encoding -Wno-everything)
set_source_files_properties(EmbedHost.cpp PROPERTIES COMPILE_OPTIONS "-Wall")

if(PLATFORM STREQUAL "macos")
    add_executable(ons_embed_test EmbedTest.cpp)
    target_link_libraries(ons_embed_test PRIVATE ons_embed
        ${DEPS}/lib/libSDL2_mixer.a ${DEPS}/lib/libSDL2_image.a
        ${DEPS}/lib/libSDL2_ttf.a ${DEPS}/lib/libfreetype.a ${DEPS}/lib/libSDL2.a
        bz2 iconv
        "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreFoundation"
        "-framework Foundation" "-framework CoreVideo" "-framework Carbon"
        "-framework IOKit" "-framework CoreServices" "-framework AppKit")
endif()
