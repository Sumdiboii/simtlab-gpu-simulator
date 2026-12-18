cmake_minimum_required(VERSION 3.20)
project(SimtLabCudaReferences LANGUAGES CXX)

option(SIMTLAB_ENABLE_CUDA "Enable CUDA language support" OFF)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(SIMTLAB_ENABLE_CUDA)
    include(CheckLanguage)
    check_language(CUDA)
    if(NOT CMAKE_CUDA_COMPILER)
        message(FATAL_ERROR
            "SIMTLAB_ENABLE_CUDA is ON, but no CUDA compiler was found. "
            "Install a CUDA Toolkit on this machine or set CMAKE_CUDA_COMPILER.")
    endif()
    enable_language(CUDA)
    set(CMAKE_CUDA_STANDARD 14)
    set(CMAKE_CUDA_STANDARD_REQUIRED ON)
    set(CMAKE_CUDA_EXTENSIONS OFF)
endif()

add_executable(cuda_reference_stub src/main.cpp)
if(SIMTLAB_ENABLE_CUDA)
    target_sources(cuda_reference_stub PRIVATE src/cuda_stub.cu src/vector_add.cu src/reduction.cu)
    target_compile_definitions(cuda_reference_stub PRIVATE SIMTLAB_ENABLE_CUDA=1)

    add_executable(cuda_reference_benchmark src/benchmark.cu src/vector_add.cu src/reduction.cu
        src/vector_add_reference.cpp src/reduction_reference.cpp)
    target_include_directories(cuda_reference_benchmark PRIVATE include)
endif()

add_library(cuda_vector_add_reference src/vector_add_reference.cpp)
target_include_directories(cuda_vector_add_reference PUBLIC include)

add_library(cuda_reduction_reference src/reduction_reference.cpp)
target_include_directories(cuda_reduction_reference PUBLIC include)

include(CTest)
if(BUILD_TESTING)
    add_executable(cuda_vector_add_reference_test tests/vector_add_reference_test.cpp)
    target_link_libraries(cuda_vector_add_reference_test PRIVATE cuda_vector_add_reference)
    add_test(NAME cuda_vector_add_reference_test COMMAND cuda_vector_add_reference_test)
    add_executable(cuda_reduction_reference_test tests/reduction_reference_test.cpp)
    target_link_libraries(cuda_reduction_reference_test PRIVATE cuda_reduction_reference)
    add_test(NAME cuda_reduction_reference_test COMMAND cuda_reduction_reference_test)
endif()
