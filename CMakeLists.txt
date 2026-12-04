cmake_minimum_required(VERSION 3.16)

project(AudioReactionSystem LANGUAGES CXX)

add_library(AudioReactionSystem STATIC
    AudioReactionSystem/AudioLevelMeter.cpp
    AudioReactionSystem/AudioSample.cpp
    AudioReactionSystem/AudioSampleRecorder.cpp
    AudioReactionSystem/AudioTriggerDetector.cpp
)
target_compile_features(AudioReactionSystem PUBLIC cxx_std_17)
target_include_directories(AudioReactionSystem PUBLIC AudioReactionSystem)

add_executable(AudioLevelMonitor
    AudioReactionSystem/AudioLevelMonitor.cpp
    AudioReactionSystem/ListenerDisplay.cpp
    AudioReactionSystem/SignalOutputObserver.cpp
)
target_link_libraries(AudioLevelMonitor PRIVATE AudioReactionSystem)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
    pkg_check_modules(SDL2_TTF QUIET IMPORTED_TARGET SDL2_ttf)
    if(SDL2_FOUND AND SDL2_TTF_FOUND)
        target_link_libraries(AudioLevelMonitor PRIVATE PkgConfig::SDL2 PkgConfig::SDL2_TTF)
        target_compile_definitions(AudioLevelMonitor PRIVATE AUDIO_REACTION_WITH_SDL=1)
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(AudioTriggerTests Tests/AudioTriggerTests.cpp)
    target_link_libraries(AudioTriggerTests PRIVATE AudioReactionSystem)
    add_test(NAME AudioTriggerTests COMMAND AudioTriggerTests)
endif()
