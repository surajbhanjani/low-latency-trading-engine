# hft_set_warnings(<target>)
# Applies a strict, portable warning set to a target. Warnings become errors
# when HFT_WARNINGS_AS_ERRORS is ON (default ON; CI relies on it).
function(hft_set_warnings target)
    if(MSVC)
        set(warnings /W4 /permissive-)
        if(HFT_WARNINGS_AS_ERRORS)
            list(APPEND warnings /WX)
        endif()
    else()
        set(warnings
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
            -Wconversion
            -Wsign-conversion
            -Wold-style-cast
            -Wcast-align
            -Wunused
            -Woverloaded-virtual
            -Wnull-dereference
            -Wdouble-promotion
            -Wformat=2
            -Wimplicit-fallthrough
            -Wnon-virtual-dtor)
        if(HFT_WARNINGS_AS_ERRORS)
            list(APPEND warnings -Werror)
        endif()
    endif()
    target_compile_options(${target} PRIVATE ${warnings})
endfunction()

# hft_enable_sanitizers(<target>)
# Adds AddressSanitizer + UndefinedBehaviorSanitizer when HFT_ENABLE_SANITIZERS
# is ON. Sanitizer builds are for correctness, never for performance numbers.
function(hft_enable_sanitizers target)
    if(HFT_ENABLE_SANITIZERS AND NOT MSVC)
        set(flags -fsanitize=address,undefined -fno-omit-frame-pointer
                  -fno-sanitize-recover=all)
        target_compile_options(${target} PRIVATE ${flags})
        target_link_options(${target} PRIVATE ${flags})
    endif()
endfunction()
