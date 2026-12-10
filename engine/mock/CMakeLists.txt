add_executable(estagibrowser_engine_mock
    main.cpp
)

target_link_libraries(estagibrowser_engine_mock
    PRIVATE
        estagibrowser_core
)
