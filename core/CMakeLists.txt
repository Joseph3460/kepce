find_package(CURL REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)

file(GLOB KEPCE_CORE_SOURCES CONFIGURE_DEPENDS *.cpp)
add_library(kepce-core STATIC ${KEPCE_CORE_SOURCES})
target_include_directories(kepce-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepce-core PUBLIC CURL::libcurl SQLite::SQLite3 Threads::Threads)
