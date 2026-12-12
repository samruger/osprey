cmake_minimum_required(VERSION 3.21)
project(osprey LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus WebSockets Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB osprey_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM osprey_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(osprey_core STATIC ${osprey_sources})
target_include_directories(osprey_core PUBLIC src)
target_link_libraries(osprey_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::WebSockets)
target_compile_options(osprey_core PUBLIC -Wall -Wextra)

add_executable(osprey src/main.cpp src/resources.qrc)
target_link_libraries(osprey PRIVATE osprey_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(osprey_tests tests/osprey_tests.cpp src/resources.qrc)
target_link_libraries(osprey_tests PRIVATE osprey_core Qt6::Test)
add_test(NAME osprey_tests COMMAND osprey_tests)
set_tests_properties(osprey_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS osprey RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/osprey.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/osprey.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES share/osprey.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME osprey-charts.svg)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/osprey)
