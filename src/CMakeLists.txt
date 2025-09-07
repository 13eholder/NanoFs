add_executable(main main.cc)
target_include_directories(main
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_BINARY_DIR}/src
        ${PROJECT_BINARY_DIR}
)
target_link_libraries(main fmt::fmt leveldb folly)