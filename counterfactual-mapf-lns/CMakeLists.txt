cmake_minimum_required (VERSION 3.16)
project(tackle LANGUAGES CXX)
set (CMAKE_CXX_STANDARD 14)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)

# Keep compatibility with Boost 1.81's classic FindBoost integration.
if(POLICY CMP0167)
    cmake_policy(SET CMP0167 OLD)
endif()

IF(NOT CMAKE_BUILD_TYPE)
    SET(CMAKE_BUILD_TYPE "RELEASE")
ENDIF()

include_directories("inc" "inc/CBS" "inc/PIBT")
file(GLOB SOURCES "src/*.cpp" "src/CBS/*.cpp" "src/PIBT/*.cpp")
add_executable(tackle ${SOURCES})

# Find Boost
set(Boost_NO_BOOST_CMAKE ON)
find_package(Boost REQUIRED COMPONENTS program_options system filesystem)

# The bundled headers keep all experiment builds on the same Eigen version.
option(TACKLE_USE_BUNDLED_EIGEN "Use upstream's bundled Eigen 3.4.0 headers" ON)
if(TACKLE_USE_BUNDLED_EIGEN)
    add_library(tackle_bundled_eigen INTERFACE)
    target_include_directories(tackle_bundled_eigen SYSTEM INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/inc/eigen3")
    add_library(Eigen3::Eigen ALIAS tackle_bundled_eigen)
    message(STATUS "Using bundled Eigen headers (3.4.0)")
else()
    find_package(Eigen3 3.3 REQUIRED NO_MODULE)
endif()

include_directories( ${Boost_INCLUDE_DIRS} )
target_link_libraries(tackle ${Boost_LIBRARIES} Eigen3::Eigen)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_counterfactual_memory ../tests/test_counterfactual_memory.cpp)
    target_include_directories(test_counterfactual_memory PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME counterfactual_memory_semantics COMMAND test_counterfactual_memory)
    add_executable(test_counterfactual_selector ../tests/test_counterfactual_selector.cpp)
    target_include_directories(test_counterfactual_selector PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME counterfactual_selector_semantics COMMAND test_counterfactual_selector)
    add_executable(test_path_change_association ../tests/test_path_change_association.cpp)
    target_include_directories(test_path_change_association PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME path_change_association_semantics COMMAND test_path_change_association)
    add_executable(test_mass_matched_memory ../tests/test_mass_matched_memory.cpp)
    target_include_directories(test_mass_matched_memory PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME mass_matched_memory_semantics COMMAND test_mass_matched_memory)
    add_executable(test_capped_recovery_memory ../tests/test_capped_recovery_memory.cpp)
    target_include_directories(test_capped_recovery_memory PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME capped_recovery_memory_semantics COMMAND test_capped_recovery_memory)
    add_executable(test_mean_preserving_memory ../tests/test_mean_preserving_memory.cpp)
    target_include_directories(test_mean_preserving_memory PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME mean_preserving_memory_semantics COMMAND test_mean_preserving_memory)
    add_executable(test_decision_anchor_memory ../tests/test_decision_anchor_memory.cpp)
    target_include_directories(test_decision_anchor_memory PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/inc")
    add_test(NAME decision_anchor_memory_semantics COMMAND test_decision_anchor_memory)

    # Exercise the public LNS configuration API itself.  The command-line
    # driver always calls configureMemory before configureMemoryAssociation,
    # so a CLI-only test cannot cover the symmetric setter-order guard.
    set(LNS_CONFIGURATION_TEST_SOURCES ${SOURCES})
    list(FILTER LNS_CONFIGURATION_TEST_SOURCES EXCLUDE REGEX "(^|/)driver\\.cpp$")
    add_executable(test_lns_memory_configuration
        ../tests/test_lns_memory_configuration.cpp
        ${LNS_CONFIGURATION_TEST_SOURCES})
    target_include_directories(test_lns_memory_configuration PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/inc/CBS"
        "${CMAKE_CURRENT_SOURCE_DIR}/inc/PIBT")
    target_compile_definitions(test_lns_memory_configuration PRIVATE
        TACKLE_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../tests/fixtures")
    target_link_libraries(test_lns_memory_configuration PRIVATE ${Boost_LIBRARIES} Eigen3::Eigen)
    add_test(NAME lns_memory_configuration_order COMMAND test_lns_memory_configuration)
endif()
