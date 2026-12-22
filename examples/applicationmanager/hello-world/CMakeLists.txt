cmake_minimum_required(VERSION 3.16)
project(hello-world LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS AppManSystemUIPrivate)

qt_standard_project_setup(REQUIRES 6.5)
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

## System-UI ##

qt_add_executable(hello-world
    main.cpp
)

if (QT_FEATURE_static)
    # This define flags us as an "appman" and allows us to link against the AppMan's private libraries
    target_compile_definitions(hello-world PRIVATE AM_COMPILING_APPMAN)
endif()

qt_add_qml_module(hello-world
    URI SystemUI
    QML_FILES
        system-ui.qml
    RESOURCES
        am-config.yaml
)

target_link_libraries(hello-world PRIVATE
    Qt::AppManSystemUIPrivate
)

## Apps ##

qt_am_create_builtin_package(hello-world.blue
    OUTPUT_DIRECTORY apps/hello-world.blue
    INSTALL_DIRECTORY ${CMAKE_INSTALL_BINDIR}/apps/hello-world.blue
    FILES
        apps/hello-world.blue/info.yaml
        apps/hello-world.blue/icon.png
        apps/hello-world.blue/main.qml
)

qt_am_create_builtin_package(hello-world.green
    OUTPUT_DIRECTORY apps/hello-world.green
    INSTALL_DIRECTORY ${CMAKE_INSTALL_BINDIR}/apps/hello-world.green
    FILES
        apps/hello-world.green/info.yaml
        apps/hello-world.green/icon.png
        apps/hello-world.green/main.qml
)

qt_am_create_builtin_package(hello-world.red
    OUTPUT_DIRECTORY apps/hello-world.red
    INSTALL_DIRECTORY ${CMAKE_INSTALL_BINDIR}/apps/hello-world.red
    FILES
        apps/hello-world.red/info.yaml
        apps/hello-world.red/icon.png
        apps/hello-world.red/main.qml
)

install(TARGETS hello-world
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
