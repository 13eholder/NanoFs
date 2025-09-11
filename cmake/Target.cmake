# 递归地添加目录下所有的文件作为库Name的源文件,并且链接到给定的依赖
macro(target_add_lib NAME)
    file(GLOB_RECURSE FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} "*.cc" "*.h")
    add_library(${NAME} STATIC ${FILES})
    target_include_directories(${NAME}
        PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_BINARY_DIR}
        ${PROJECT_BINARY_DIR}/src 
    )
    target_link_libraries(${NAME} PUBLIC ${ARGN} "")
endmacro(target_add_lib NAME)

# 创建二进制文件并设置输出目录
macro(target_add_bin NAME MAIN_FILE)
    add_executable(${NAME} ${MAIN_FILE})
    target_include_directories(${NAME}
        PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_BINARY_DIR}
        ${PROJECT_BINARY_DIR}/src 
    )
    target_link_libraries(${NAME} PUBLIC ${ARGN})
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endmacro(target_add_bin NAME MAIN_FILE)

macro(target_add_test NAME)
    file(GLOB_RECURSE FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} "*.cc")    
    add_executable(${NAME} ${FILES})
    target_include_directories(${NAME}
        PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_BINARY_DIR}
        ${PROJECT_BINARY_DIR}/src 
    )
    target_link_libraries(${NAME} PUBLIC GTest::gtest_main ${ARGN})
    add_test(NAME ${NAME} COMMAND ${NAME})
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")

endmacro(target_add_test NAME)
