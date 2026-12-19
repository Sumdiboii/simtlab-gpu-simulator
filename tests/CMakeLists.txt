add_executable(simtlab_cli_json_test cli_json_test.cpp ${PROJECT_SOURCE_DIR}/src/cli_json.cpp)
target_compile_features(simtlab_cli_json_test PRIVATE cxx_std_20)
target_include_directories(simtlab_cli_json_test PRIVATE ${PROJECT_SOURCE_DIR}/include ${RAPIDJSON_INCLUDE_DIR})
set_target_properties(simtlab_cli_json_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_cli_json_test COMMAND simtlab_cli_json_test $<TARGET_FILE:simtlab>)

add_executable(simtlab_opcode_test opcode_test.cpp)

target_compile_features(simtlab_opcode_test PRIVATE cxx_std_20)
target_include_directories(simtlab_opcode_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_opcode_test PROPERTIES CXX_EXTENSIONS OFF)

add_test(NAME simtlab_opcode_test COMMAND simtlab_opcode_test)

add_executable(simtlab_register_test register_test.cpp)

target_compile_features(simtlab_register_test PRIVATE cxx_std_20)
target_include_directories(simtlab_register_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_register_test PROPERTIES CXX_EXTENSIONS OFF)

add_test(NAME simtlab_register_test COMMAND simtlab_register_test)

add_executable(simtlab_operand_test operand_test.cpp)

target_compile_features(simtlab_operand_test PRIVATE cxx_std_20)
target_include_directories(simtlab_operand_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_operand_test PROPERTIES CXX_EXTENSIONS OFF)

add_test(NAME simtlab_operand_test COMMAND simtlab_operand_test)

add_executable(simtlab_instruction_model_test instruction_model_test.cpp)

target_compile_features(simtlab_instruction_model_test PRIVATE cxx_std_20)
target_include_directories(simtlab_instruction_model_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_instruction_model_test PROPERTIES CXX_EXTENSIONS OFF)

add_test(NAME simtlab_instruction_model_test COMMAND simtlab_instruction_model_test)

add_executable(simtlab_token_test token_test.cpp)

target_compile_features(simtlab_token_test PRIVATE cxx_std_20)
target_include_directories(simtlab_token_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_token_test PROPERTIES CXX_EXTENSIONS OFF)

add_test(NAME simtlab_token_test COMMAND simtlab_token_test)

add_executable(simtlab_lexer_test lexer_test.cpp ${PROJECT_SOURCE_DIR}/src/lexer.cpp)

target_compile_features(simtlab_lexer_test PRIVATE cxx_std_20)
target_include_directories(simtlab_lexer_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_lexer_test PROPERTIES CXX_EXTENSIONS OFF)

add_test(NAME simtlab_lexer_test COMMAND simtlab_lexer_test)

add_executable(simtlab_parser_test parser_test.cpp ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_parser_test PRIVATE cxx_std_20)
target_include_directories(simtlab_parser_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_parser_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_parser_test COMMAND simtlab_parser_test)

add_executable(simtlab_execution_state_test execution_state_test.cpp ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_execution_state_test PRIVATE cxx_std_20)
target_include_directories(simtlab_execution_state_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_execution_state_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_execution_state_test COMMAND simtlab_execution_state_test)

add_executable(simtlab_arithmetic_execution_test arithmetic_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_arithmetic_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_arithmetic_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_arithmetic_execution_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_arithmetic_execution_test COMMAND simtlab_arithmetic_execution_test)

add_executable(simtlab_predicate_execution_test predicate_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_predicate_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_predicate_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_predicate_execution_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_predicate_execution_test COMMAND simtlab_predicate_execution_test)

add_executable(simtlab_end_to_end_test end_to_end_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_end_to_end_test PRIVATE cxx_std_20)
target_include_directories(simtlab_end_to_end_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_end_to_end_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_end_to_end_test COMMAND simtlab_end_to_end_test)

add_executable(simtlab_global_memory_test global_memory_test.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp)
target_compile_features(simtlab_global_memory_test PRIVATE cxx_std_20)
target_include_directories(simtlab_global_memory_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_global_memory_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_global_memory_test PRIVATE /W4)
else()
    target_compile_options(simtlab_global_memory_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_global_memory_test COMMAND simtlab_global_memory_test)

add_executable(simtlab_effective_address_test effective_address_test.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp)
target_compile_features(simtlab_effective_address_test PRIVATE cxx_std_20)
target_include_directories(simtlab_effective_address_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_effective_address_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_effective_address_test PRIVATE /W4)
else()
    target_compile_options(simtlab_effective_address_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_effective_address_test COMMAND simtlab_effective_address_test)

add_executable(simtlab_memory_execution_test memory_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_memory_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_memory_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_memory_execution_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_memory_execution_test PRIVATE /W4)
else()
    target_compile_options(simtlab_memory_execution_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_memory_execution_test COMMAND simtlab_memory_execution_test)

add_executable(simtlab_shared_memory_test shared_memory_test.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp)
target_compile_features(simtlab_shared_memory_test PRIVATE cxx_std_20)
target_include_directories(simtlab_shared_memory_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_shared_memory_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_shared_memory_test PRIVATE /W4)
else()
    target_compile_options(simtlab_shared_memory_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_shared_memory_test COMMAND simtlab_shared_memory_test)

add_executable(simtlab_shared_memory_execution_test shared_memory_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_shared_memory_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_shared_memory_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_shared_memory_execution_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_shared_memory_execution_test PRIVATE /W4)
else()
    target_compile_options(simtlab_shared_memory_execution_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_shared_memory_execution_test COMMAND simtlab_shared_memory_execution_test)

# add_executable(simtlab_barrier_execution_test barrier_execution_test.cpp
#     ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
#     ${PROJECT_SOURCE_DIR}/src/global_memory.cpp ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
#     ${PROJECT_SOURCE_DIR}/src/parser.cpp ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
# target_compile_features(simtlab_barrier_execution_test PRIVATE cxx_std_20)
# target_include_directories(simtlab_barrier_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
# set_target_properties(simtlab_barrier_execution_test PROPERTIES CXX_EXTENSIONS OFF)
# if(MSVC)
#     target_compile_options(simtlab_barrier_execution_test PRIVATE /W4)
# else()
#     target_compile_options(simtlab_barrier_execution_test PRIVATE -Wall -Wextra -Wpedantic)
# endif()
# add_test(NAME simtlab_barrier_execution_test COMMAND simtlab_barrier_execution_test)

add_executable(simtlab_barrier_execution_test barrier_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_barrier_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_barrier_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_barrier_execution_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_barrier_execution_test PRIVATE /W4)
else()
    target_compile_options(simtlab_barrier_execution_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_barrier_execution_test COMMAND simtlab_barrier_execution_test)

add_executable(simtlab_branch_execution_test branch_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_branch_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_branch_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_branch_execution_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_branch_execution_test PRIVATE /W4)
else()
    target_compile_options(simtlab_branch_execution_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_branch_execution_test COMMAND simtlab_branch_execution_test)

add_executable(simtlab_launch_geometry_test launch_geometry_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_launch_geometry_test PRIVATE cxx_std_20)
target_include_directories(simtlab_launch_geometry_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_launch_geometry_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_launch_geometry_test PRIVATE /W4)
else()
    target_compile_options(simtlab_launch_geometry_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_launch_geometry_test COMMAND simtlab_launch_geometry_test)

add_executable(simtlab_block_execution_test block_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_block_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_block_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_block_execution_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_block_execution_test PRIVATE /W4)
else()
    target_compile_options(simtlab_block_execution_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_block_execution_test COMMAND simtlab_block_execution_test)

add_executable(simtlab_grid_execution_test grid_execution_test.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/grid_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp)
target_compile_features(simtlab_grid_execution_test PRIVATE cxx_std_20)
target_include_directories(simtlab_grid_execution_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_grid_execution_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_grid_execution_test PRIVATE /W4)
else()
    target_compile_options(simtlab_grid_execution_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_grid_execution_test COMMAND simtlab_grid_execution_test)

add_executable(simtlab_performance_stats_test performance_stats_test.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/grid_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp)
target_compile_features(simtlab_performance_stats_test PRIVATE cxx_std_20)
target_include_directories(simtlab_performance_stats_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_performance_stats_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_performance_stats_test PRIVATE /W4)
else()
    target_compile_options(simtlab_performance_stats_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_performance_stats_test COMMAND simtlab_performance_stats_test)

add_executable(simtlab_sm_resource_limits_test sm_resource_limits_test.cpp)
target_compile_features(simtlab_sm_resource_limits_test PRIVATE cxx_std_20)
target_include_directories(simtlab_sm_resource_limits_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_sm_resource_limits_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_sm_resource_limits_test COMMAND simtlab_sm_resource_limits_test)

add_executable(simtlab_sm_block_resource_usage_test sm_block_resource_usage_test.cpp)
target_compile_features(simtlab_sm_block_resource_usage_test PRIVATE cxx_std_20)
target_include_directories(simtlab_sm_block_resource_usage_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_sm_block_resource_usage_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_sm_block_resource_usage_test COMMAND simtlab_sm_block_resource_usage_test)

add_executable(simtlab_sm_occupancy_test sm_occupancy_test.cpp)
target_compile_features(simtlab_sm_occupancy_test PRIVATE cxx_std_20)
target_include_directories(simtlab_sm_occupancy_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_sm_occupancy_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_sm_occupancy_test COMMAND simtlab_sm_occupancy_test)

add_executable(simtlab_basic_warp_scheduler_test basic_warp_scheduler_test.cpp)
target_compile_features(simtlab_basic_warp_scheduler_test PRIVATE cxx_std_20)
target_include_directories(simtlab_basic_warp_scheduler_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_basic_warp_scheduler_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_basic_warp_scheduler_test COMMAND simtlab_basic_warp_scheduler_test)

add_executable(simtlab_warp_readiness_tracker_test warp_readiness_tracker_test.cpp)
target_compile_features(simtlab_warp_readiness_tracker_test PRIVATE cxx_std_20)
target_include_directories(simtlab_warp_readiness_tracker_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_warp_readiness_tracker_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME simtlab_warp_readiness_tracker_test COMMAND simtlab_warp_readiness_tracker_test)

add_executable(simtlab_vector_workload_test vector_workload_test.cpp
    ${PROJECT_SOURCE_DIR}/src/vector_workloads.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/grid_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_vector_workload_test PRIVATE cxx_std_20)
target_include_directories(simtlab_vector_workload_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_vector_workload_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_vector_workload_test PRIVATE /W4)
else()
    target_compile_options(simtlab_vector_workload_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_vector_workload_test COMMAND simtlab_vector_workload_test)

add_executable(simtlab_reduction_workload_test reduction_workload_test.cpp
    ${PROJECT_SOURCE_DIR}/src/reduction_workloads.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/grid_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_reduction_workload_test PRIVATE cxx_std_20)
target_include_directories(simtlab_reduction_workload_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_reduction_workload_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_reduction_workload_test PRIVATE /W4)
else()
    target_compile_options(simtlab_reduction_workload_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_reduction_workload_test COMMAND simtlab_reduction_workload_test)

add_executable(simtlab_matrix_workload_test matrix_workload_test.cpp
    ${PROJECT_SOURCE_DIR}/src/matrix_workloads.cpp
    ${PROJECT_SOURCE_DIR}/src/execution_state.cpp
    ${PROJECT_SOURCE_DIR}/src/block_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/block_synchronization.cpp
    ${PROJECT_SOURCE_DIR}/src/grid_execution.cpp
    ${PROJECT_SOURCE_DIR}/src/global_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/shared_memory.cpp
    ${PROJECT_SOURCE_DIR}/src/parser.cpp
    ${PROJECT_SOURCE_DIR}/src/lexer.cpp)
target_compile_features(simtlab_matrix_workload_test PRIVATE cxx_std_20)
target_include_directories(simtlab_matrix_workload_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(simtlab_matrix_workload_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(simtlab_matrix_workload_test PRIVATE /W4)
else()
    target_compile_options(simtlab_matrix_workload_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME simtlab_matrix_workload_test COMMAND simtlab_matrix_workload_test)
