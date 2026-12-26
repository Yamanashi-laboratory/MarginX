add_executable(marginx_tests
  main.cpp
  core_test.cpp
  adapters_test.cpp
  app_test.cpp
  cli_test.cpp)
target_link_libraries(marginx_tests PRIVATE marginx_cli marginx_app marginx_adapters)
target_compile_definitions(marginx_tests PRIVATE MARGINX_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

foreach(group core adapters app cli)
  add_test(NAME ${group} COMMAND marginx_tests ${group})
endforeach()

# 実際の JoSIM が必要。見つからなければスキップする
add_test(NAME josim_regression
  COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/josim_regression.sh $<TARGET_FILE:MarginX> ${PROJECT_SOURCE_DIR})
set_tests_properties(josim_regression PROPERTIES SKIP_RETURN_CODE 77)
