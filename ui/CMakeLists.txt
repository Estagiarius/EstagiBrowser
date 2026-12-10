cmake_minimum_required(VERSION 3.16)

include(BB10Qt4)

set(UI_MOC_HEADERS
    src/EngineSupervisor.hpp
    src/ForeignViewportController.hpp
    src/PlatformIntegration.hpp
    src/BrowserApp.hpp
)

qt4_wrap_cpp(UI_MOC_SOURCES ${UI_MOC_HEADERS})

add_executable(estagibrowser
    src/main.cpp
    src/EngineSupervisor.cpp
    src/ForeignViewportController.cpp
    src/PlatformIntegration.cpp
    src/BrowserApp.cpp
    ${UI_MOC_SOURCES}
)

target_include_directories(estagibrowser PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../core/include"
    "${ESTAGIBROWSER_GENERATED_DIR}"
    "/opt/bb10-sdk/target/qnx6/usr/include/qt4/QtNetwork"
    "/opt/bb10-sdk/target/qnx6/usr/include/qt4/QtSql"
    "/opt/bb10-sdk/target/qnx6/usr/include/qt4/QtGui"
)

target_link_libraries(estagibrowser PRIVATE
    estagibrowser_core
    bbcascades
    bbcascadespickers
    bbdata
    bbdevice
    bbmultimedia
    bbplatform
    bbsystem
    bb
    QtDeclarative
    QtSql
    QtNetwork
    QtGui
    QtCore
    sqlite3
    socket
    screen
    bps
)
