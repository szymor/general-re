find_package(Threads REQUIRED)
add_executable(general_cli main.cpp)
set_target_properties(general_cli PROPERTIES OUTPUT_NAME general-cli)
target_link_libraries(general_cli PRIVATE general_ai general_warnings Threads::Threads)
