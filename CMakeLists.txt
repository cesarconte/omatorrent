cmake_minimum_required(VERSION 3.21)
project(omatorrent LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB omatorrent_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omatorrent_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omatorrent_core STATIC ${omatorrent_sources})
target_include_directories(omatorrent_core PUBLIC src)
target_link_libraries(omatorrent_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(omatorrent_core PUBLIC -Wall -Wextra)
target_compile_definitions(omatorrent_core PRIVATE
  OMATORRENT_SOURCE_NOVA_DIR="${CMAKE_SOURCE_DIR}/data/nova3"
)

add_executable(omatorrent src/main.cpp src/resources.qrc)
target_link_libraries(omatorrent PRIVATE omatorrent_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omatorrent_tests tests/omatorrent_tests.cpp src/resources.qrc)
target_link_libraries(omatorrent_tests PRIVATE omatorrent_core Qt6::Test)
add_test(NAME omatorrent_tests COMMAND omatorrent_tests)
set_tests_properties(omatorrent_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omatorrent RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY data/nova3 DESTINATION ${CMAKE_INSTALL_DATADIR}/omatorrent PATTERN "__pycache__" EXCLUDE)
install(FILES share/omatorrent.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omatorrent.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omatorrent)
