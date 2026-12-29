if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    return()
endif()

set(ASM_SOURCES
    ${SOURCE_DIR}/asm/ftola.cpp
    ${SOURCE_DIR}/asm/snapvector.cpp
)

add_compile_options(-fno-strict-aliasing -fwrapv -pipe -fno-operator-names -Wno-narrowing)

# no fused multiply-add, client and server need the same results on all CPUs
add_compile_options(-ffp-contract=off)

# no build machine paths in the binaries
add_compile_options("-fmacro-prefix-map=${SOURCE_DIR}/=")

if(ARCH STREQUAL "x86_64")
    add_compile_options(-march=x86-64-v3)
    if(MINGW)
        # Windows stack is only 16 byte aligned, GCC assumes 32
        add_compile_options(-Wa,-muse-unaligned-vector-move)
        add_link_options(-Wa,-muse-unaligned-vector-move)
    endif()
endif()

if(MF_WARNINGS)
    add_compile_options(-Wall -Wextra -Wuninitialized -Wno-unused-parameter -Wno-sign-compare
        -Wno-missing-field-initializers -Wno-unused-variable -Wno-unused-function)
else()
    add_compile_options(-w)
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(-fpermissive -Wno-psabi)
    add_link_options(-Wno-psabi)
else()
    add_compile_options(-ferror-limit=0)
endif()

if(MF_SANITIZE)
    add_compile_options(-fsanitize=${MF_SANITIZE} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${MF_SANITIZE})
endif()
