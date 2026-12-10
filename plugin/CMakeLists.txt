cmake_minimum_required(VERSION 3.20)
if(NOT PROJECT_NAME)
    project(kate-scl-plugin VERSION 0.1 LANGUAGES CXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(BUILD_KATE_PLUGIN "Build the Kate plugin (needs KF6 TextEditor)" ON)
option(BUILD_TESTING "Build tests" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core)

# Checker core: QtCore only
add_library(sclchecker STATIC src/sclchecker.cpp)
target_include_directories(sclchecker PUBLIC src)
target_link_libraries(sclchecker PUBLIC Qt6::Core)
set_target_properties(sclchecker PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(scl-lint src/scl-lint.cpp)
target_link_libraries(scl-lint PRIVATE sclchecker)
include(GNUInstallDirs)
install(TARGETS scl-lint DESTINATION ${CMAKE_INSTALL_BINDIR})

if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(sclchecker_test tests/sclchecker_test.cpp)
    target_link_libraries(sclchecker_test PRIVATE sclchecker Qt6::Test)
    target_compile_definitions(sclchecker_test PRIVATE SCL_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/../tests")
    add_test(NAME sclchecker_test COMMAND sclchecker_test)
endif()

if(BUILD_KATE_PLUGIN)
    find_package(ECM 6.0 REQUIRED NO_MODULE)
    list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
    include(KDEInstallDirs)
    include(KDECMakeSettings)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    find_package(KF6 6.0 REQUIRED COMPONENTS TextEditor I18n CoreAddons)

    kcoreaddons_add_plugin(sclplugin SOURCES src/sclplugin.cpp INSTALL_NAMESPACE "kf6/ktexteditor")
    target_compile_definitions(sclplugin PRIVATE TRANSLATION_DOMAIN="sclplugin")
    target_link_libraries(sclplugin PRIVATE sclchecker KF6::TextEditor KF6::I18n KF6::CoreAddons Qt6::Widgets)
endif()
