# =============================================================================
# Patch Nuklear's nk_utf_validate (run as FetchContent PATCH_COMMAND)
# =============================================================================
# NK_BETWEEN(x, a, b) uses an exclusive upper bound, so upstream rejects the top
# code point of every UTF-8 length class (U+007F, U+07FF, U+FFFF, U+10FFFF) and
# fails to reject the last surrogate U+DFFF. Idempotent: a no-op once patched or
# if upstream changes these lines.

foreach (_file nuklear.h src/nuklear_utf8.c)
    if (NOT EXISTS "${_file}")
        continue()
    endif ()
    file(READ "${_file}" _content)
    set(_original "${_content}")
    string(REPLACE "NK_BETWEEN(*u, nk_utfmin[i], nk_utfmax[i])"
                   "NK_BETWEEN(*u, nk_utfmin[i], nk_utfmax[i] + 1)" _content "${_content}")
    string(REPLACE "NK_BETWEEN(*u, 0xD800, 0xDFFF)"
                   "NK_BETWEEN(*u, 0xD800, 0xDFFF + 1)" _content "${_content}")
    if (NOT _content STREQUAL _original)
        file(WRITE "${_file}" "${_content}")
        message(STATUS "nuklearpp: patched UTF-8 range check in ${_file}")
    endif ()
endforeach ()
