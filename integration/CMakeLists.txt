cmake_minimum_required(VERSION 3.16)
project(LayerChecks LANGUAGES CXX)
enable_testing()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8 /MP)
endif()

get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(logic "${repo}/battle/logic")
set(SPIRE_BUILD_TESTS ON CACHE BOOL "Test the battle logic")
add_subdirectory("${logic}" battle)
add_executable(run_battle_check run_battle_check.cpp "${repo}/src/match.cpp" "${repo}/run_session.cpp")
target_link_libraries(run_battle_check PRIVATE spire_battle)
target_include_directories(run_battle_check PRIVATE "${repo}")
foreach(mode IN ITEMS settlement replay)
    add_test(NAME cross_layer_${mode} COMMAND run_battle_check "${logic}/data" ${mode})
    set_tests_properties(cross_layer_${mode} PROPERTIES TIMEOUT 30)
endforeach()

# Compile each interface combination separately. No game target or mock SDK.
set(COCOS_ROOT "" CACHE PATH "Cocos2d-x source tree")
set(COCOS_DEPS "${COCOS_ROOT}/external" CACHE PATH "Third-party include tree for the chosen SDK")
if(COCOS_ROOT)
    if(NOT EXISTS "${COCOS_ROOT}/cocos/cocos2d.h")
        message(FATAL_ERROR "COCOS_ROOT must point at the SDK root")
    endif()
    file(GLOB interaction CONFIGURE_DEPENDS "${repo}/battle/interaction/*.cpp")
    file(GLOB qa CONFIGURE_DEPENDS "${repo}/battle/QA/battle_interaction_*.cpp")
    file(GLOB rendering CONFIGURE_DEPENDS "${repo}/render/*.cpp")
    option(COCOS_317 "Use the MSVC compatibility definitions for Cocos2d-x 3.17" OFF)
    function(probe target api_dir)
        add_library(${target} OBJECT EXCLUDE_FROM_ALL ${ARGN})
        target_compile_definitions(${target} PRIVATE WIN32 _WINDOWS UNICODE _UNICODE CC_STATIC
            _CRT_SECURE_NO_WARNINGS _SCL_SECURE_NO_WARNINGS NOMINMAX)
        if(MSVC AND COCOS_317)
            # CCString.h in stock 3.17 inherits from std::binary_function.
            target_compile_definitions(${target} PRIVATE _HAS_AUTO_PTR_ETC=1 CC_ENABLE_CHIPMUNK_INTEGRATION=1)
        endif()
        # Each variant must see one set of public headers. The QA directory
        # bundles its own copies and uses quoted includes relative to them.
        target_include_directories(${target} PRIVATE
            "${repo}/battle/${api_dir}" "${logic}/include/spire/battle" "${logic}/include" "${repo}"
            "${COCOS_ROOT}" "${COCOS_ROOT}/cocos" "${COCOS_ROOT}/extensions"
            "${COCOS_ROOT}/cocos/platform" "${COCOS_ROOT}/cocos/platform/win32"
            "${COCOS_ROOT}/cocos/base" "${COCOS_ROOT}/cocos/audio/include"
            "${COCOS_ROOT}/cocos/editor-support" "${COCOS_DEPS}" "${COCOS_ROOT}/external"
            "${COCOS_DEPS}/win32-specific/gles/include/OGLES"
            "${COCOS_DEPS}/glfw3/include/win32" "${COCOS_DEPS}/chipmunk/include"
            "${COCOS_DEPS}/bullet/include/bullet" "${COCOS_DEPS}/freetype2/include/win32")
    endfunction()
    probe(check_interaction interaction ${interaction})
    probe(check_rendering interaction ${rendering})
    probe(check_bridge interaction bridge_check.cpp)
    probe(check_qa QA ${qa} "${repo}/battle/QA/tests/interaction_win32.cpp")
    probe(check_qa_bridge QA bridge_check.cpp)
endif()
