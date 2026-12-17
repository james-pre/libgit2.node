cmake_minimum_required(VERSION 3.30)
project(libgit2_node)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_definitions(NAPI_VERSION=10)

add_definitions(
	-DNODE_ADDON_API_CPP_EXCEPTIONS
	-DNODE_ADDON_API_CPP_EXCEPTIONS_ALL
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBGIT2 REQUIRED IMPORTED_TARGET libgit2>=1.9)

if(NOT EXISTS "${CMAKE_SOURCE_DIR}/deps/napi-schema/CMakeLists.txt")
	message(FATAL_ERROR "napi-schema is missing. Run `git submodule update --init`.")
endif()

add_subdirectory(deps/napi-schema)

file(GLOB SRC CONFIGURE_DEPENDS "src/*.cxx")

add_library(${PROJECT_NAME} SHARED ${SRC} ${CMAKE_JS_SRC})
set_target_properties(${PROJECT_NAME} PROPERTIES
	PREFIX ""
	OUTPUT_NAME "libgit2"
	SUFFIX ".node"
	LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib"
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib"
)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_JS_INC})
target_link_libraries(${PROJECT_NAME} PRIVATE ${CMAKE_JS_LIB} PkgConfig::LIBGIT2 napi-schema)
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_26)
target_compile_options(${PROJECT_NAME} PRIVATE -freflection)
