cmake_minimum_required(VERSION 3.20)
project(SCO VERSION 0.6.1 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)
option(SCO_WARNINGS_AS_ERRORS "Treat SCO compilation warnings as errors" ON)

function(sco_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        if(SCO_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
        if(SCO_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

add_library(sco_core STATIC src/context.cpp src/history.cpp src/redundancy.cpp src/resolution.cpp src/compiler.cpp src/extraction.cpp)
add_library(SCO::core ALIAS sco_core)
set_target_properties(sco_core PROPERTIES EXPORT_NAME core CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
target_compile_features(sco_core PUBLIC cxx_std_20)
target_include_directories(sco_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
sco_set_warnings(sco_core)

if(BUILD_TESTING)
    find_package(Threads REQUIRED)
    add_executable(sco_contract_tests tests/context_tests.cpp)
    target_link_libraries(sco_contract_tests PRIVATE SCO::core Threads::Threads)
    set_target_properties(sco_contract_tests PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_contract_tests)
    foreach(case IN ITEMS identity empty unicode nul invalid_utf8 invalid_role structured tool
                          zero_id duplicate_id decreasing_id limits count_limit message_limit
                          total_limit exact_limits no_partial ownership repeatability concurrent)
        add_test(NAME sco.${case} COMMAND sco_contract_tests ${case})
    endforeach()
    add_executable(sco_history_tests tests/history_tests.cpp)
    target_link_libraries(sco_history_tests PRIVATE SCO::core Threads::Threads)
    set_target_properties(sco_history_tests PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_history_tests)
    foreach(case IN ITEMS append empty invalid_configuration cumulative_limits atomic_append
                          cross_batch_id aliases provenance invalid_span invalid_record
                          atomic_annotation record_limits repeatability growth independent)
        add_test(NAME sco.history.${case} COMMAND sco_history_tests ${case})
    endforeach()
    add_executable(sco_redundancy_tests tests/redundancy_tests.cpp)
    target_link_libraries(sco_redundancy_tests PRIVATE SCO::core Threads::Threads)
    set_target_properties(sco_redundancy_tests PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_redundancy_tests)
    foreach(case IN ITEMS empty exact roles kinds unknown same_source chronology bytes
                          correction limits budget repeatability oracle concurrent)
        add_test(NAME sco.repetition.${case} COMMAND sco_redundancy_tests ${case})
    endforeach()
    add_executable(sco_resolution_tests tests/resolution_tests.cpp)
    target_link_libraries(sco_resolution_tests PRIVATE SCO::core Threads::Threads)
    set_target_properties(sco_resolution_tests PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_resolution_tests)
    foreach(case IN ITEMS empty conflict repeat chain chronology isolation same_source inactive unknown
                          invalid duplicate limits budget stale atomic oracle concurrent)
        add_test(NAME sco.resolution.${case} COMMAND sco_resolution_tests ${case})
    endforeach()
    add_executable(sco_compiler_tests tests/compiler_tests.cpp)
    target_link_libraries(sco_compiler_tests PRIVATE SCO::core Threads::Threads)
    set_target_properties(sco_compiler_tests PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_compiler_tests)
    foreach(case IN ITEMS unchanged repeat replacement conflict scope role kind partial annotations
                          protected_tail dependency protection stale invalid duplicate witness limits
                          resolution_failure chronology oracle concurrent ownership preservation chain unicode atomic)
        add_test(NAME sco.compiler.${case} COMMAND sco_compiler_tests ${case})
    endforeach()
    add_executable(sco_extraction_tests tests/extraction_tests.cpp)
    target_link_libraries(sco_extraction_tests PRIVATE SCO::core Threads::Threads)
    set_target_properties(sco_extraction_tests PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_extraction_tests)
    foreach(case IN ITEMS empty grammar forms adversarial roles annotations cursor stale limits
                          budget overflow ownership repeatability oracle concurrent pipeline)
        add_test(NAME sco.extraction.${case} COMMAND sco_extraction_tests ${case})
    endforeach()
    add_executable(sco_extraction_evaluation tests/extraction_evaluation.cpp)
    target_link_libraries(sco_extraction_evaluation PRIVATE SCO::core)
    set_target_properties(sco_extraction_evaluation PROPERTIES CXX_EXTENSIONS OFF)
    sco_set_warnings(sco_extraction_evaluation)
    add_test(NAME sco.extraction_eval.behavior COMMAND sco_extraction_evaluation behavior)
    add_test(NAME sco.extraction_eval.contract COMMAND sco_extraction_evaluation contract)
endif()

install(TARGETS sco_core EXPORT SCOTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT SCOTargets NAMESPACE SCO:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SCO)
configure_package_config_file(cmake/SCOConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/SCOConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SCO)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/SCOConfigVersion.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY ExactVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/SCOConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/SCOConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SCO)
