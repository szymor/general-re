add_library(general_engine STATIC
  battle.cpp economy.cpp game.cpp map.cpp orders.cpp save.cpp tables.cpp)
target_include_directories(general_engine PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(general_engine PRIVATE general_warnings)
