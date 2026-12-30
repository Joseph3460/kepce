add_executable(kepce-cli main.cpp)
target_link_libraries(kepce-cli PRIVATE kepce-core)
target_compile_definitions(kepce-cli PRIVATE KEPCE_VERSION="${PROJECT_VERSION}")
install(TARGETS kepce-cli)
