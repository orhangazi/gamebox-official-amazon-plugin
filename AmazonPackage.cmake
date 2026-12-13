function(amazon_package package helper)
    set(src "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    add_executable(AmazonStorePlugin "${src}/main.cpp")
    target_link_libraries(AmazonStorePlugin PRIVATE Qt6::Core)
    target_compile_features(AmazonStorePlugin PRIVATE cxx_std_17)
    set_target_properties(AmazonStorePlugin PROPERTIES OUTPUT_NAME plugin RUNTIME_OUTPUT_DIRECTORY "${package}")
    add_custom_target(AmazonPackage ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${package}/dependencies"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${helper}" "${package}/dependencies/nile.exe"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${src}/manifest.json" "${package}/manifest.json"
        DEPENDS AmazonStorePlugin VERBATIM)
endfunction()

function(amazon_distribution package destination)
    set(src "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(files ${nile_files} "${src}/NOTICE.md" )
    add_dependencies(AmazonPackage gamebox_nile)
    add_custom_command(TARGET AmazonPackage POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files} "${package}/dependencies" VERBATIM)
    install(TARGETS AmazonStorePlugin RUNTIME DESTINATION "${destination}")
    install(FILES "${src}/manifest.json" DESTINATION "${destination}")
    install(FILES ${files} DESTINATION "${destination}/dependencies")
endfunction()
