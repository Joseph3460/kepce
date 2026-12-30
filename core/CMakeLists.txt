find_package(CURL REQUIRED)
find_package(SQLite3 REQUIRED)
# CMake'in eski sürümlerinde hedefin adı farklıdır.
if(TARGET SQLite3::SQLite3)
  set(KEPCE_SQLITE SQLite3::SQLite3)
else()
  set(KEPCE_SQLITE SQLite::SQLite3)
endif()
find_package(Threads REQUIRED)

file(GLOB KEPCE_CORE_SOURCES CONFIGURE_DEPENDS *.cpp)
add_library(kepce-core STATIC ${KEPCE_CORE_SOURCES})
target_include_directories(kepce-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepce-core PUBLIC CURL::libcurl ${KEPCE_SQLITE} Threads::Threads)
