cmake_minimum_required(VERSION 3.16)
project(sqlite-mem-hier VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MEMHIER_ENABLE_AVX2 "Enable AVX2 SIMD kernels" ON)
option(MEMHIER_BUILD_EXTENSION "Build SQLite loadable extension" ON)
option(MEMHIER_BUILD_TESTS "Build unit tests" ON)

find_package(SQLite3 REQUIRED)

set(MEMHIER_CORE_SOURCES
  src/types.cpp
  src/simd_distance.cpp
  src/lru_cache.cpp
  src/hnsw_index.cpp
  src/memory_store.cpp
  src/query_engine.cpp
)

add_library(memhier STATIC ${MEMHIER_CORE_SOURCES})
target_include_directories(memhier PUBLIC include)
target_link_libraries(memhier PUBLIC SQLite::SQLite3)
target_compile_options(memhier PRIVATE -Wall -Wextra -Wpedantic)

if(MEMHIER_ENABLE_AVX2)
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag("-mavx2 -mfma" COMPILER_SUPPORTS_AVX2)
  if(COMPILER_SUPPORTS_AVX2)
    target_compile_options(memhier PRIVATE -mavx2 -mfma -DHAVE_AVX2=1)
  endif()
endif()

if(MEMHIER_BUILD_EXTENSION)
  add_library(memhier_sqlite MODULE src/extension/memhier_sqlite.cpp)
  target_link_libraries(memhier_sqlite PRIVATE memhier)
  set_target_properties(memhier_sqlite PROPERTIES
    PREFIX ""
    OUTPUT_NAME "memhier"
  )
endif()

if(MEMHIER_BUILD_TESTS)
  enable_testing()
  add_executable(test_simd tests/test_simd.cpp)
  target_link_libraries(test_simd PRIVATE memhier)
  add_test(NAME simd COMMAND test_simd)

  add_executable(test_cache tests/test_cache.cpp)
  target_link_libraries(test_cache PRIVATE memhier)
  add_test(NAME cache COMMAND test_cache)

  add_executable(test_hnsw tests/test_hnsw.cpp)
  target_link_libraries(test_hnsw PRIVATE memhier)
  add_test(NAME hnsw COMMAND test_hnsw)
endif()

add_executable(basic_search examples/basic_search.cpp)
target_link_libraries(basic_search PRIVATE memhier)
