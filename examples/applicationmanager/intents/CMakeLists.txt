cmake_minimum_required(VERSION 3.16)
project(intents LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS AppManSystemUIPrivate)

qt_standard_project_setup(REQUIRES 6.5)
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

## System-UI ##

qt_add_executable(intents
    main.cpp
)

if (QT_FEATURE_static)
    # This define flags us as an "appman" and allows us to link against the AppMan's private libraries
    target_compile_definitions(intents PRIVATE AM_COMPILING_APPMAN)
endif()

qt_add_qml_module(shared
    URI shared
    QML_FILES
        shared/IntentsApplicationWindow.qml
        shared/IntentsUIPage.qml
    OUTPUT_DIRECTORY
        imports/shared
)

qt_add_qml_module(intents
    URI SystemUI
    QML_FILES
        system-ui.qml
    RESOURCES
        am-config.yaml
    IMPORT_PATH
        ${CMAKE_CURRENT_BINARY_DIR}/imports
)

target_link_libraries(intents PRIVATE
    Qt::AppManSystemUIPrivate
)

## Apps ##


qt_am_create_builtin_package(intents.red
    OUTPUT_DIRECTORY apps/intents.red
    INSTALL_DIRECTORY ${CMAKE_INSTALL_BINDIR}/apps/intents.red
    FILES
        apps/intents.red/info.yaml
        apps/intents.red/icon.png
        apps/intents.red/main.qml
)

qt_am_create_builtin_package(intents.blue
    OUTPUT_DIRECTORY apps/intents.blue
    INSTALL_DIRECTORY ${CMAKE_INSTALL_BINDIR}/apps/intents.blue
    FILES
        apps/intents.blue/info.yaml
        apps/intents.blue/icon.png
        apps/intents.blue/main.qml
)

qt_am_create_builtin_package(intents.green
    OUTPUT_DIRECTORY apps/intents.green
    INSTALL_DIRECTORY ${CMAKE_INSTALL_BINDIR}/apps/intents.green
    FILES
        apps/intents.green/info.yaml
        apps/intents.green/icon.png
        apps/intents.green/main.qml
)

install(TARGETS intents
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(TARGETS shared
    LIBRARY DESTINATION "${CMAKE_INSTALL_BINDIR}/imports/shared"
)
install (FILES ${CMAKE_CURRENT_BINARY_DIR}/imports/shared/qmldir DESTINATION "${CMAKE_INSTALL_BINDIR}/imports/shared")
