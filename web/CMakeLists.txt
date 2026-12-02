# Stage the client-side static site into the build tree. The compiler runs in
# the browser (web/worker.js loads bfc.wasm and Graphviz), so this target just
# assembles static files. The wasm module itself is produced separately by
# scripts/build-wasm.sh into web/wasm/ and copied in if present.

set(SITE_DIST_DIR ${CMAKE_BINARY_DIR}/site)

# index.html is not copied: stamp-version.cmake writes it last, with the
# bundle's version filled in.
set(SITE_STATIC_FILES
    app.js
    worker.js
    highlight.js
    style.css
    prism.css
    prism.js
    favicon.ico
    favicon.svg
)

# Programs offered in the page's Example menu, from the test programs.
set(SITE_EXAMPLES
    helloworld.b
    hi_n.b
    fib.b
    factorial.b
    multiply.b
    sierpinski.b
)

# Start from an empty directory so files removed from the bundle do not
# linger in it, or in the version hash.
set(_site_copy_commands
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${SITE_DIST_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SITE_DIST_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SITE_DIST_DIR}/examples
)
foreach(f ${SITE_STATIC_FILES})
    list(APPEND _site_copy_commands
        COMMAND ${CMAKE_COMMAND} -E copy
            ${CMAKE_CURRENT_SOURCE_DIR}/${f} ${SITE_DIST_DIR}/${f})
endforeach()
foreach(f ${SITE_EXAMPLES})
    list(APPEND _site_copy_commands
        COMMAND ${CMAKE_COMMAND} -E copy
            ${CMAKE_SOURCE_DIR}/test/res/${f} ${SITE_DIST_DIR}/examples/${f})
endforeach()

add_custom_target(site
    ${_site_copy_commands}
    # Vendored Graphviz wasm module and its licence.
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor ${SITE_DIST_DIR}/vendor
    # The bfc wasm module, if it has been built. Warn rather than fail so the
    # target is useful without the Emscripten toolchain on PATH.
    COMMAND ${CMAKE_COMMAND}
        -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/wasm
        -DDST=${SITE_DIST_DIR}/wasm
        -P ${CMAKE_CURRENT_SOURCE_DIR}/copy-wasm.cmake
    COMMAND ${CMAKE_COMMAND}
        -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/index.html
        -DDIST=${SITE_DIST_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/stamp-version.cmake
    COMMENT "Staging client-side static site into ${SITE_DIST_DIR}"
    VERBATIM
)
