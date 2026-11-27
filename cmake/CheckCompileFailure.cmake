if(NOT DEFINED CXX_COMPILER OR NOT DEFINED SOURCE_DIR OR
   NOT DEFINED BINARY_DIR OR NOT DEFINED CASE OR NOT DEFINED EXPECT)
    message(FATAL_ERROR "compile-failure checker is missing an argument")
endif()

set(source "${SOURCE_DIR}/tests/compile_fail/${CASE}.cc")
set(includes
    "${SOURCE_DIR}/Model/include"
    "${SOURCE_DIR}/Ir/include"
    "${SOURCE_DIR}/Protocol/include"
    "${SOURCE_DIR}/Editor/include"
    "${SOURCE_DIR}/Editor/src"
    "${SOURCE_DIR}/FileSystem/include"
    "${SOURCE_DIR}/Planner/include"
    "${SOURCE_DIR}/Interpreter/include"
    "${SOURCE_DIR}/Plugin/include"
    "${BINARY_DIR}/_deps/mvcchive-src/include")

set(arguments)
if(CXX_COMPILER_ID MATCHES "MSVC")
    list(APPEND arguments /std:c++latest /Zs /EHsc /W4 /WX)
    foreach(include IN LISTS includes)
        list(APPEND arguments "/I${include}")
    endforeach()
else()
    list(APPEND arguments -std=c++23 -fsyntax-only -Wall -Wextra -Wpedantic -Werror)
    foreach(include IN LISTS includes)
        list(APPEND arguments "-I${include}")
    endforeach()
endif()
list(APPEND arguments "${source}")

execute_process(
    COMMAND "${CXX_COMPILER}" ${arguments}
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error)

if(status EQUAL 0)
    message(FATAL_ERROR
        "compile-failure fixture '${CASE}' unexpectedly compiled")
endif()
string(FIND "${output}\n${error}" "${EXPECT}" marker)
if(marker EQUAL -1)
    message(FATAL_ERROR
        "compile-failure fixture '${CASE}' failed without '${EXPECT}':\n"
        "${output}\n${error}")
endif()
message(STATUS "compile failure verified: ${CASE}")
