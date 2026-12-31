# gtk-qt-file-dialog: Qt's file dialog as a program of its own, for GTK
cmake_minimum_required(VERSION 3.16)
project(gtk-qt-file-dialog VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
include(GNUInstallDirs)

# The Qt that the desktop's file dialog is made for
set(QT_MAJOR "" CACHE STRING "5 or 6; without it, Qt 6 if it is installed")
if(NOT QT_MAJOR)
    find_package(Qt6 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        set(QT_MAJOR 6)
    else()
        set(QT_MAJOR 5)
    endif()
endif()
find_package(Qt${QT_MAJOR} REQUIRED COMPONENTS Widgets)

add_executable(gtk-qt-file-dialog main.cpp)
target_link_libraries(gtk-qt-file-dialog PRIVATE Qt${QT_MAJOR}::Widgets)
target_compile_definitions(gtk-qt-file-dialog PRIVATE QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII)
target_compile_options(gtk-qt-file-dialog PRIVATE -Wall -Wextra)

# On Wayland, KWindowSystem places the dialog over the application's window.
if(QT_MAJOR EQUAL 6)
    find_package(KF6WindowSystem QUIET)
    if(KF6WindowSystem_FOUND)
        target_link_libraries(gtk-qt-file-dialog PRIVATE KF6::WindowSystem)
        target_compile_definitions(gtk-qt-file-dialog PRIVATE HAVE_KWINDOWSYSTEM)
    else()
        message(STATUS "No KF6WindowSystem: on Wayland, the dialog is not tied to the application's window")
    endif()
endif()

install(TARGETS gtk-qt-file-dialog DESTINATION ${CMAKE_INSTALL_BINDIR})
