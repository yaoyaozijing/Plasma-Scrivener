cmake_minimum_required(VERSION 3.22)
project(plasma-scrivener VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(BUILD_TESTING "Build the unit tests" OFF)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Qml Xml Concurrent)
find_package(KF6 6.0 REQUIRED COMPONENTS I18n Package)
find_package(Plasma 6.0 REQUIRED)

set(APPLET_ID io.github.yaoyaozijing.scrivenertargets)

# Reading projects; shared by the QML module and the tests.
add_library(scrivcore STATIC
    src/scrivproject.cpp
    src/rtftext.cpp
    src/winesupport.cpp
    3rdparty/wordcount/src/WordCount.cpp
)
set_target_properties(scrivcore PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(scrivcore PUBLIC src PRIVATE 3rdparty/wordcount/include)
target_compile_definitions(scrivcore PRIVATE WORDCOUNT_STATIC)
target_link_libraries(scrivcore PUBLIC Qt6::Core Qt6::Xml)

ecm_add_qml_module(scrivenertargetsplugin URI ${APPLET_ID} VERSION 1.0 GENERATE_PLUGIN_SOURCE)
target_sources(scrivenertargetsplugin PRIVATE
    src/projectlist.cpp src/projectlist.h
    src/scrivenerproject.cpp src/scrivenerproject.h
)
target_link_libraries(scrivenertargetsplugin PRIVATE scrivcore Qt6::Qml Qt6::Concurrent)
ecm_finalize_qml_module(scrivenertargetsplugin DESTINATION ${KDE_INSTALL_QMLDIR})

plasma_install_package(package ${APPLET_ID})
ki18n_install(po)

# Unit tests: cmake -DBUILD_TESTING=ON, then run ctest.
if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 6.6 REQUIRED COMPONENTS Test)
    add_executable(scrivtest tests/scrivtest.cpp src/projectlist.cpp src/projectlist.h
                             src/scrivenerproject.cpp src/scrivenerproject.h)
    target_link_libraries(scrivtest PRIVATE scrivcore Qt6::Test Qt6::Qml Qt6::Concurrent)
    add_test(NAME scrivtest COMMAND scrivtest)
endif()
