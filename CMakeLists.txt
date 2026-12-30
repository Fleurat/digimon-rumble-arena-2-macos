cmake_minimum_required(VERSION 3.21)

# Build nativo de Digimon Rumble Arena 2 (SLUS_210.67).
#
# Usa o runtime do PS2Recomp (external/PS2Recomp) como biblioteca e compila o
# código gerado (generated/) em targets separados, para iterar rápido:
#   dra2_generated  ~78k funções recompiladas (unity build + PCH, -O2)
#   dra2            executável: tabela de funções (-O0), overrides e main
#
# Mexer num override recompila só o override. Rodar o ps2_recomp de novo exige
# reconfigurar (cmake -S . -B build), porque o glob de generated/ é feito só na
# configuração. Isso é de propósito: com CONFIGURE_DEPENDS, cada build re-checaria 78k arquivos.

project(DRA2Recomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(PS2RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/PS2Recomp" CACHE PATH "Clone do PS2Recomp")
set(DRA2_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated" CACHE PATH "Saída do ps2_recomp")
set(DRA2_UNITY_BATCH 32 CACHE STRING "Funções por TU no unity build do código gerado")

if(NOT EXISTS "${PS2RECOMP_DIR}/ps2xRuntime/CMakeLists.txt")
    message(FATAL_ERROR "PS2Recomp não encontrado em ${PS2RECOMP_DIR}")
endif()
if(NOT EXISTS "${DRA2_GENERATED_DIR}/register_functions.cpp")
    message(FATAL_ERROR "Código gerado não encontrado em ${DRA2_GENERATED_DIR}: rode o ps2_recomp antes")
endif()

# GCC/Clang no x86-64 precisam habilitar SSE4.1/AVX2 explicitamente (PS2Recomp#261).
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64" AND NOT MSVC)
    add_compile_options(-march=x86-64-v3)
endif()

# Runtime e IOP do upstream. EXCLUDE_FROM_ALL: o ps2EntryRunner do upstream não é usado.
# Desliga logs agressivos por padrão: PS2_FUNCTION_LOG_TRACKER faz flush() em disco
# a cada entrada/saída de função MIPS (~4 MB/s e ~25% do tempo de quadro).
option(PS2X_ENABLE_AGRESSIVE_LOGS "Enable very verbose/agressive PS2 runtime logs" OFF)
set(PS2X_IS_ARM_TARGET OFF)
# ARM64 (Apple Silicon): o runtime usa intrínsecos SSE, traduzidos para NEON pelo
# sse2neon. Mesma configuração do CMakeLists raiz do PS2Recomp.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64|ARM64")
    set(PS2X_IS_ARM_TARGET ON)
    include(FetchContent)
    FetchContent_Declare(
        sse2neon
        GIT_REPOSITORY https://github.com/DLTcollab/sse2neon.git
        GIT_TAG v1.9.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(sse2neon)
    include_directories(${sse2neon_SOURCE_DIR})
    add_compile_definitions(USE_SSE2NEON)
endif()
add_subdirectory("${PS2RECOMP_DIR}/ps2xIOP" ps2xIOP EXCLUDE_FROM_ALL)
add_subdirectory("${PS2RECOMP_DIR}/ps2xRuntime" ps2xRuntime EXCLUDE_FROM_ALL)

set(RT_DIR "${PS2RECOMP_DIR}/ps2xRuntime")

# ---------------------------------------------------------------------------
# Código recompilado (sem register_functions.cpp)
# ---------------------------------------------------------------------------
file(GLOB DRA2_GENERATED_SOURCES "${DRA2_GENERATED_DIR}/*.cpp")
list(REMOVE_ITEM DRA2_GENERATED_SOURCES
    "${DRA2_GENERATED_DIR}/register_functions.cpp"
    "${DRA2_GENERATED_DIR}/vu1_recompiled.cpp"
)
list(SORT DRA2_GENERATED_SOURCES)

add_library(dra2_generated STATIC ${DRA2_GENERATED_SOURCES})
target_include_directories(dra2_generated PUBLIC "${DRA2_GENERATED_DIR}")
target_link_libraries(dra2_generated PUBLIC ps2_runtime)
set_target_properties(dra2_generated PROPERTIES
    UNITY_BUILD ON
    UNITY_BUILD_BATCH_SIZE "${DRA2_UNITY_BATCH}"
)
target_precompile_headers(dra2_generated PRIVATE
    "${RT_DIR}/include/ps2_runtime_macros.h"
    "${RT_DIR}/include/ps2_runtime.h"
    "${DRA2_GENERATED_DIR}/ps2_recompiled_functions.h"
    "${DRA2_GENERATED_DIR}/ps2_recompiled_stubs.h"
    "${RT_DIR}/include/ps2_syscalls.h"
    "${RT_DIR}/include/ps2_stubs.h"
)

# ---------------------------------------------------------------------------
# Executável
# ---------------------------------------------------------------------------
file(GLOB DRA2_OVERRIDE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/overrides/*.cpp")

# A tabela gerada é um único construtor gigante, que o clang da Apple demora
# demais para compilar. Aqui ela vira um array de dados percorrido por um laço.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(DRA2_REGISTER_TABLE "${CMAKE_CURRENT_BINARY_DIR}/register_functions_table.cpp")
add_custom_command(
    OUTPUT "${DRA2_REGISTER_TABLE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/compact_register_table.py"
            "${DRA2_GENERATED_DIR}/register_functions.cpp" "${DRA2_REGISTER_TABLE}"
    DEPENDS "${DRA2_GENERATED_DIR}/register_functions.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/compact_register_table.py"
    VERBATIM
)

add_executable(dra2
    "${RT_DIR}/src/main.cpp"
    "${DRA2_REGISTER_TABLE}"
    ${DRA2_OVERRIDE_SOURCES}
)
target_link_libraries(dra2 PRIVATE ps2_runtime dra2_generated)
# Headers internos do runtime usados pelos overrides (ex.: ps2_iop_transport.h)
target_include_directories(dra2 PRIVATE "${RT_DIR}/src/lib")

# A tabela de funções é um construtor com ~360k atribuições. Com -O2 o GCC leva
# cerca de 28 min; -O0 basta, porque roda uma vez só, no boot.
set_source_files_properties("${DRA2_REGISTER_TABLE}"
    PROPERTIES COMPILE_OPTIONS "-O0")

# Etapa 3 (opcional, desligado por padrão): sink shadow paraLLEl-GS.
# Requer o checkout pinado (tools/build_gs_replay.sh já o prepara em .cache/).
option(DRA2_ENABLE_PARALLEL_GS "Espelhar GIF no paraLLEl-GS (shadow, DRA2_GS_BACKEND=gpu-shadow)" OFF)
if(DRA2_ENABLE_PARALLEL_GS)
    set(DRA2_PARALLEL_GS_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/.cache/parallel-gs-source"
        CACHE PATH "Checkout pinado do paraLLEl-GS")
    if(NOT EXISTS "${DRA2_PARALLEL_GS_SOURCE}/gs/gs_interface.hpp")
        message(FATAL_ERROR "paraLLEl-GS não encontrado em ${DRA2_PARALLEL_GS_SOURCE}: rode tools/build_gs_replay.sh")
    endif()
    set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
    set(GRANITE_AUDIO OFF CACHE BOOL "" FORCE)
    add_subdirectory("${DRA2_PARALLEL_GS_SOURCE}" parallel-gs EXCLUDE_FROM_ALL)
    target_sources(dra2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parallel_gs/dra2_parallel_gs.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parallel_gs/dra2_hd_textures.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parallel_gs/dra2_shader_list.cpp")
    # xxhash.h (0.8.3, https://github.com/Cyan4973/xxHash): nomes das texturas HD.
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/xxhash/xxhash.h")
        message(FATAL_ERROR "Falta external/xxhash/xxhash.h (ver docs/macos.md)")
    endif()
    target_include_directories(dra2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/external/xxhash")
    target_include_directories(dra2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parallel_gs")
    target_link_libraries(dra2 PRIVATE parallel-gs)
    target_compile_definitions(dra2 PRIVATE DRA2_HAS_PARALLEL_GS=1)
endif()

# Otimização guiada por perfil (PGO, só Clang): "generate" grava contadores
# enquanto o jogo roda; "use" recompila o código quente guiado por eles. O ciclo
# inteiro está em tools/macos_pgo.sh; sem DRA2_PGO o build não muda.
set(DRA2_PGO "" CACHE STRING "PGO do código quente: vazio, generate ou use")
set(DRA2_PGO_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/.cache/pgo/dra2.profdata"
    CACHE FILEPATH "Perfil usado com DRA2_PGO=use")
if(DRA2_PGO)
    if(DRA2_PGO STREQUAL "generate")
        set(DRA2_PGO_FLAGS -fprofile-generate)
        target_sources(dra2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tools/pgo_flush.cpp")
    elseif(DRA2_PGO STREQUAL "use")
        set(DRA2_PGO_FLAGS "-fprofile-use=${DRA2_PGO_PROFILE}")
    else()
        message(FATAL_ERROR "DRA2_PGO deve ser vazio, generate ou use")
    endif()
    foreach(target ps2_runtime ps2_iop dra2 parallel-gs granite-vulkan)
        if(TARGET ${target})
            target_compile_options(${target} PRIVATE ${DRA2_PGO_FLAGS})
        endif()
    endforeach()
    target_link_options(dra2 PRIVATE ${DRA2_PGO_FLAGS})
endif()

if(PS2X_ENABLE_DEBUG_UI)
    target_sources(dra2 PRIVATE "${RT_DIR}/src/lib/ps2_debug_panel.cpp")
    target_link_libraries(dra2 PRIVATE rlImGui imgui)
    target_compile_definitions(dra2 PRIVATE PS2X_ENABLE_DEBUG_UI=1)
endif()

# Offline diagnostic tool; never part of the normal game target.
add_executable(dra2-vu-replay EXCLUDE_FROM_ALL tools/vu_replay.cpp)
target_link_libraries(dra2-vu-replay PRIVATE ps2_runtime)

# Microprogramas VU1 transpilados AOT (opcional, gerado por tools/vu1_transpile.py).
# Compilado com -ffp-contract=off para preservar arredondamento exato de FMAC (bit-a-bit).
if(EXISTS "${DRA2_GENERATED_DIR}/vu1_recompiled.cpp")
    set_source_files_properties("${DRA2_GENERATED_DIR}/vu1_recompiled.cpp"
        PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
    target_sources(dra2 PRIVATE "${DRA2_GENERATED_DIR}/vu1_recompiled.cpp")
    target_sources(dra2-vu-replay PRIVATE "${DRA2_GENERATED_DIR}/vu1_recompiled.cpp")
endif()

# Targeted HLE regression; no guest code or window required.
add_executable(dra2-test-gs-crt EXCLUDE_FROM_ALL tools/test_gs_crt.cpp)
target_link_libraries(dra2-test-gs-crt PRIVATE ps2_runtime)
