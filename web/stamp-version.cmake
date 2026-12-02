# Stamp the staged index.html with a version: the first 12 hex digits of a
# SHA-256 over every other staged file. index.html puts it on each asset URL
# as ?v=, and app.js and worker.js pass it on to everything they load, so any
# change to the bundle changes every URL and a browser never mixes cached
# files from two deploys.
#
# Usage: cmake -DSRC=<web/index.html> -DDIST=<site dir> -P stamp-version.cmake
file(GLOB_RECURSE _files RELATIVE "${DIST}" "${DIST}/*")
list(REMOVE_ITEM _files index.html)
list(SORT _files)

set(_digests "")
foreach(f ${_files})
    file(SHA256 "${DIST}/${f}" _h)
    string(APPEND _digests "${f} ${_h}\n")
endforeach()
string(SHA256 _all "${_digests}")
string(SUBSTRING "${_all}" 0 12 SITE_VERSION)

configure_file("${SRC}" "${DIST}/index.html" @ONLY)
message(STATUS "Stamped site version ${SITE_VERSION}")
