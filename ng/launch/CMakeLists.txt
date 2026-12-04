# SPDX-License-Identifier: LGPL-2.1-or-later
# NG Launch: the pre-screen of a starting program (see src/main.cpp). A project of its own inside Breeze NG's
# sources: built by the installer's part "launch" (ng/install-desktop.sh), Wayland only.
cmake_minimum_required(VERSION 3.20)
project(ng-launch VERSION 0.1 LANGUAGES C CXX) # (C: the protocol code wayland-scanner writes)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Widgets DBus WaylandClient)
find_package(KF6WindowSystem REQUIRED)
find_package(PlasmaWaylandProtocols REQUIRED)
find_package(LayerShellQt REQUIRED)

add_executable(ng-launch src/main.cpp src/skeleton.cpp src/skeleton.h)
# the lights of an Aurora window, Breeze NG's own (ng/auroralights.h): the pre-screen is painted as a window is
target_include_directories(ng-launch PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
# the protocol the panel's task manager learns of starting programs with
qt_generate_wayland_protocol_client_sources(ng-launch FILES ${PLASMA_WAYLAND_PROTOCOLS_DIR}/plasma-window-management.xml)
target_compile_definitions(ng-launch PRIVATE NG_LAUNCH_VERSION="${PROJECT_VERSION}")
target_link_libraries(ng-launch PRIVATE Qt6::Widgets Qt6::DBus Qt6::WaylandClient KF6::WindowSystem LayerShellQt::Interface)

install(TARGETS ng-launch RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/ng-launch.desktop.in ng-launch.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ng-launch.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# started with the session: where the desktop looks for that (a package gives /etc/xdg/autostart; the installer copies
# the file into the user's own autostart folder itself)
set(NG_LAUNCH_AUTOSTART_DIR "" CACHE PATH "Install the desktop file here too, to start ng-launch with the session")
if(NG_LAUNCH_AUTOSTART_DIR)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ng-launch.desktop DESTINATION ${NG_LAUNCH_AUTOSTART_DIR})
endif()
install(DIRECTORY kwin/ DESTINATION ${CMAKE_INSTALL_DATADIR}/kwin/scripts/nglaunch)
install(DIRECTORY kwin-effect/ DESTINATION ${CMAKE_INSTALL_DATADIR}/kwin/effects/nglauncheffect)

# a tool to try it with: starts a program as a launcher would (not installed, not built unless asked for)
add_executable(ng-launch-try EXCLUDE_FROM_ALL src/try.cpp)
target_link_libraries(ng-launch-try PRIVATE Qt6::Widgets KF6::WindowSystem)
