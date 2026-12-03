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

add_executable(AudioLevelMonitor AudioReactionSystem/AudioLevelMonitor.cpp)
target_link_libraries(AudioLevelMonitor PRIVATE AudioReactionSystem)

include(CTest)
if(BUILD_TESTING)
    add_executable(AudioTriggerTests Tests/AudioTriggerTests.cpp)
    target_link_libraries(AudioTriggerTests PRIVATE AudioReactionSystem)
    add_test(NAME AudioTriggerTests COMMAND AudioTriggerTests)
endif()
