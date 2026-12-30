add_executable(content_shell_stub
    main.cpp
)

target_link_libraries(content_shell_stub
    PRIVATE
        estagibrowser_core
        screen
        socket
)
