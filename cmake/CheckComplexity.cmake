find_program(OMEN_EXECUTABLE omen)
if(NOT OMEN_EXECUTABLE)
    message(FATAL_ERROR "omen was not found on PATH")
endif()

execute_process(
    COMMAND "${OMEN_EXECUTABLE}" -p "${SOURCE_DIR}" complexity
            --gate error --max-cyclomatic 3
    RESULT_VARIABLE cyclomatic_status
    OUTPUT_VARIABLE cyclomatic_output
    ERROR_VARIABLE cyclomatic_error)
if(NOT cyclomatic_status EQUAL 0)
    message(FATAL_ERROR
        "omen cyclomatic gate failed:\n${cyclomatic_output}${cyclomatic_error}")
endif()

execute_process(
    COMMAND "${OMEN_EXECUTABLE}" -f json -p "${SOURCE_DIR}" complexity --top 0
    RESULT_VARIABLE json_status
    OUTPUT_VARIABLE json_output
    ERROR_VARIABLE json_error)
if(NOT json_status EQUAL 0)
    message(FATAL_ERROR "omen JSON report failed:\n${json_error}")
endif()

string(JSON file_count LENGTH "${json_output}" files)
if(file_count EQUAL 0)
    message(FATAL_ERROR "omen returned no source files")
endif()

set(violations)
math(EXPR last_file "${file_count} - 1")
foreach(file_index RANGE 0 "${last_file}")
    string(JSON path GET "${json_output}" files "${file_index}" path)
    string(JSON function_count LENGTH "${json_output}" files "${file_index}" functions)
    if(function_count EQUAL 0)
        continue()
    endif()
    math(EXPR last_function "${function_count} - 1")
    foreach(function_index RANGE 0 "${last_function}")
        string(JSON name GET "${json_output}" files "${file_index}"
            functions "${function_index}" name)
        string(JSON cyclomatic GET "${json_output}" files "${file_index}"
            functions "${function_index}" metrics cyclomatic)
        string(JSON lines GET "${json_output}" files "${file_index}"
            functions "${function_index}" metrics lines)
        if(cyclomatic GREATER_EQUAL 4 OR lines GREATER_EQUAL 80)
            list(APPEND violations
                "${path} :: ${name} cyc=${cyclomatic} lines=${lines}")
        endif()
    endforeach()
endforeach()

if(violations)
    string(REPLACE ";" "\n" report "${violations}")
    message(FATAL_ERROR "omen function-size/cyclomatic violations:\n${report}")
endif()

message(STATUS "omen complexity gate passed")
