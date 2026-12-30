cmake_minimum_required(VERSION 3.25)

string(RANDOM LENGTH 16 run)
set(work "${CMAKE_CURRENT_BINARY_DIR}/english-${run}")
file(MAKE_DIRECTORY "${work}/restored")

function(run_cli)
    execute_process(COMMAND "${CLI}" ${ARGV} OUTPUT_VARIABLE output COMMAND_ERROR_IS_FATAL ANY)
    string(REPLACE "\r\n" "\n" output "${output}")
    set(output "${output}" PARENT_SCOPE)
endfunction()

# Byte-for-byte comparison - fail the test if the restored file differs from the source.
function(require_same first second)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${first}" "${second}" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

# Every sample returns under its original name with its original bytes.
set(samples telegram station-letter alice-chapter-1 alice)
foreach(name IN LISTS samples)
    set(input "${SOURCE_DIR}/examples/input/${name}.txt")
    list(APPEND inputs "${input}")
    run_cli(encode "${input}" "${work}/${name}.huf")
    file(READ "${work}/${name}.huf" magic LIMIT 4 HEX)
    if(NOT magic STREQUAL "454e5452")
        message(FATAL_ERROR "Expected an ENTR archive for ${name} (magic ${magic})")
    endif()
    run_cli(decode "${work}/${name}.huf" "${work}/restored")
    require_same("${input}" "${work}/restored/${name}.txt")
endforeach()

# Keep the downloadable example and the published measurements reproducible.
set(letter "${SOURCE_DIR}/examples/input/station-letter.txt")
require_same("${work}/station-letter.huf" "${SOURCE_DIR}/examples/output/station-letter.huf")
run_cli(compare ${inputs})
file(READ "${SOURCE_DIR}/docs/results.md" results)
string(REPLACE "\r\n" "\n" results "${results}")
string(FIND "${results}" "${output}" position)
if(position EQUAL -1)
    message(FATAL_ERROR "docs/results.md does not contain the current measurements:\n${output}")
endif()

# Archives from the first format version still open.
run_cli(decode "${SOURCE_DIR}/tests/fixtures/station-letter-v1.huf" "${work}/legacy.txt")
require_same("${letter}" "${work}/legacy.txt")
file(REMOVE_RECURSE "${work}")
