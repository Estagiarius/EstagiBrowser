add_library(estagibrowser_core STATIC
    src/UrlResolver.cpp
    src/JsonLite.cpp
    src/IpcProtocol.cpp
    src/IpcTransport.cpp
    src/TabManager.cpp
    src/MemoryGovernor.cpp
    src/StorageManager.cpp
    src/ContentBlocker.cpp
    src/ShortcutController.cpp
    src/DownloadUtil.cpp
)

target_include_directories(estagibrowser_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${ESTAGIBROWSER_GENERATED_DIR}"
)

target_link_libraries(estagibrowser_core
    PUBLIC
        sqlite3
)

if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX" OR CMAKE_SYSTEM_NAME STREQUAL "Generic")
    target_link_libraries(estagibrowser_core PUBLIC socket)
endif()
