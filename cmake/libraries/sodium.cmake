# libsodium (ISC), AES-256-GCM for encrypted pk3s. It uses the AES instructions of the processor
option(USE_SEALED_PACKS "Read sealed paks" ON)

set(MF_SEALED_PACKS ${USE_SEALED_PACKS})
if(NOT USE_SEALED_PACKS)
    return()
endif()

set(SODIUM_VERSION 1.0.23)
set(SODIUM_SHA256 7a43b97568d3a6b6dbfe1ccef8f13a7a0a04d8ec06499c0353014d5bfe47adf4)
set(SODIUM_SOURCE ${CMAKE_SOURCE_DIR}/deps/libsodium-${SODIUM_VERSION})
set(INTERNAL_SODIUM_DIR ${SODIUM_SOURCE}/src/libsodium)

# downloaded once
if(NOT EXISTS ${INTERNAL_SODIUM_DIR}/include/sodium/version.h)
    set(SODIUM_ARCHIVE ${CMAKE_BINARY_DIR}/libsodium.tar.gz)
    file(DOWNLOAD https://github.com/jedisct1/libsodium/releases/download/${SODIUM_VERSION}-RELEASE/libsodium-${SODIUM_VERSION}.tar.gz
        ${SODIUM_ARCHIVE} EXPECTED_HASH SHA256=${SODIUM_SHA256} TLS_VERIFY ON)
    file(ARCHIVE_EXTRACT INPUT ${SODIUM_ARCHIVE} DESTINATION ${CMAKE_SOURCE_DIR}/deps)
    file(COPY ${SODIUM_SOURCE}/builds/msvc/version.h DESTINATION ${INTERNAL_SODIUM_DIR}/include/sodium)
endif()

file(GLOB_RECURSE SODIUM_SOURCES ${INTERNAL_SODIUM_DIR}/*.c)
add_library(internal_sodium STATIC ${SODIUM_SOURCES})
# files are compiled for different instruction sets, which must not be mixed at link time
set_target_properties(internal_sodium PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
target_compile_options(internal_sodium PRIVATE -w)
target_include_directories(internal_sodium PUBLIC ${INTERNAL_SODIUM_DIR}/include PRIVATE ${INTERNAL_SODIUM_DIR}/include/sodium)
target_compile_definitions(internal_sodium PUBLIC SODIUM_STATIC=1 PRIVATE CONFIGURED=1 NATIVE_LITTLE_ENDIAN=1
    HAVE_ATOMIC_OPS=1 HAVE_INTTYPES_H=1 HAVE_STDINT_H=1)
if(NOT MSVC)
    target_compile_definitions(internal_sodium PRIVATE HAVE_C11_MEMORY_FENCES=1 HAVE_GCC_MEMORY_FENCES=1 HAVE_INLINE_ASM=1
        HAVE_TI_MODE=1 TLS=_Thread_local)
endif()
if(NOT WIN32)
    target_compile_definitions(internal_sodium PRIVATE HAVE_PTHREAD=1)
endif()
if(APPLE)
    target_compile_definitions(internal_sodium PRIVATE HAVE_ARC4RANDOM=1 HAVE_ARC4RANDOM_BUF=1 HAVE_MEMSET_S=1)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(internal_sodium PRIVATE _GNU_SOURCE=1 HAVE_GETAUXVAL=1 HAVE_SYS_AUXV_H=1 HAVE_SYS_RANDOM_H=1)
endif()
if(ARCH STREQUAL "x86_64")
    target_compile_definitions(internal_sodium PRIVATE HAVE_CPUID=1 HAVE_XGETBV_ASM=1 HAVE_MMINTRIN_H=1 HAVE_EMMINTRIN_H=1
        HAVE_PMMINTRIN_H=1 HAVE_TMMINTRIN_H=1 HAVE_SMMINTRIN_H=1 HAVE_AVXINTRIN_H=1 HAVE_AVX2INTRIN_H=1 HAVE_WMMINTRIN_H=1
        HAVE_RDRAND=1)
else()
    target_compile_definitions(internal_sodium PRIVATE HAVE_ARMCRYPTO=1)
endif()

list(APPEND CLIENT_DEFINITIONS USE_SEALED_PACKS)
list(APPEND CLIENT_LIBRARIES internal_sodium)
