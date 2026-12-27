cmake_minimum_required(VERSION 3.16)
project(SpireBattle LANGUAGES CXX)

file(GLOB battle_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/battle/*.cpp")
add_library(spire_battle STATIC ${battle_sources})
target_compile_features(spire_battle PUBLIC cxx_std_17)
target_include_directories(spire_battle PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
if(MSVC)
    target_compile_options(spire_battle PUBLIC /utf-8)
    target_compile_definitions(spire_battle PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

