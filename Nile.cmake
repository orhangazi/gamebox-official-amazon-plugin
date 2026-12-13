set(nile_dir "${CMAKE_CURRENT_BINARY_DIR}/nile-bundle")
file(MAKE_DIRECTORY "${nile_dir}")
function(nile_asset name url hash)
    set(path "${nile_dir}/${name}")
    if(NOT EXISTS "${path}")
        file(DOWNLOAD "${url}" "${path}" EXPECTED_HASH "SHA256=${hash}" TLS_VERIFY ON)
    endif()
    file(SHA256 "${path}" actual)
    if(NOT actual STREQUAL hash)
        message(FATAL_ERROR "nile checksum mismatch: ${name}")
    endif()
endfunction()
nile_asset(source.zip "https://codeload.github.com/imLinguin/nile/zip/refs/tags/v1.2.0" 5716e113ad1fda5eb4696ccc48d6a771ce0ac29647c4f5c11ff6ffc6683d697a)
if(NOT EXISTS "${nile_dir}/LICENSE")
    file(ARCHIVE_EXTRACT INPUT "${nile_dir}/source.zip" DESTINATION "${nile_dir}" PATTERNS "nile-1.2.0/LICENSE.md")
    configure_file("${nile_dir}/nile-1.2.0/LICENSE.md" "${nile_dir}/LICENSE" COPYONLY)
endif()
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(nile_patch "${CMAKE_CURRENT_LIST_DIR}/nile")
set(nile_python "${CMAKE_CURRENT_BINARY_DIR}/nile-env/Scripts/python.exe")
add_custom_command(OUTPUT "${nile_dir}/dist/nile.exe" "${nile_dir}/gamebox-source.zip"
    COMMAND "${Python3_EXECUTABLE}" -m venv "${CMAKE_CURRENT_BINARY_DIR}/nile-env"
    COMMAND "${nile_python}" -m pip install --disable-pip-version-check -r "${nile_patch}/requirements.txt"
    COMMAND "${nile_python}" "${nile_patch}/build.py"
    WORKING_DIRECTORY "${nile_dir}"
    DEPENDS "${nile_dir}/source.zip" "${nile_patch}/build.py" "${nile_patch}/resume.py.in" "${nile_patch}/requirements.txt"
    VERBATIM)
add_custom_target(gamebox_nile DEPENDS "${nile_dir}/dist/nile.exe" "${nile_dir}/gamebox-source.zip")
set(nile_files "${nile_dir}/dist/nile.exe" "${nile_dir}/gamebox-source.zip" "${nile_dir}/LICENSE")
