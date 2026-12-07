add_executable(config_test config_test.cpp)
target_link_libraries(config_test PRIVATE core)

add_test(NAME config COMMAND config_test)
