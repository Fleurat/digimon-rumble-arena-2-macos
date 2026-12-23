#pragma once

#include <vector>

// Lista inicial de Dra2ShaderList, para a primeira execução: os shaders que
// partidas de teste em 1x e 2x usaram (gerada de .cache/shaders.txt). Vale para
// a versão do paraLLEl-GS fixada em tools/build_gs_replay.sh com os patches de
// patches/parallel_gs; em outra, as linhas não encontradas são ignoradas.
inline const std::vector<const char *> kShaderSeed = {
    "2f615c4b9e14a3 f 1 1 0 0 0 0 0 0 0 0 0 0",
    "aca0c309bfb34a2d 1 512 0 0 0 0 0 0 0 0 0 0 0",
    "e9f48556c2fdc37c 1f 32 0 1 1 1 0 0 0 1 1 2 7",
    "f0a8f4c84e860177 ff 1 1 0 49 4194303 16 0 0 1 1 2 6",
    "f0a8f4c84e860177 ff 0 0 0 49 4194303 16 0 0 1 1 2 6",
    "f3b55937aae51211 f 0 4194303 0 1 0 0 0 0 0 0 0 0",
    "2f615c4b9e14a3 f 1 1 1 0 0 0 0 0 0 0 0 0",
    "44e348c7626bf0a9 0 0 0 0 0 0 0 0 0 0 0 0 0",
    "f0a8f4c84e860177 ff 1 1 2 4294967295 4194303 80 0 0 1 1 2 6",
    "f0a8f4c84e860177 ff 0 0 2 4294967295 4194303 80 0 0 1 1 2 6",
    "554c91e3f34b3595 0 0 0 0 0 0 0 0 0 0 0 0 0",
    "f0a8f4c84e860177 ff 1 1 0 49 4194303 80 0 0 1 1 2 6",
    "f0a8f4c84e860177 ff 0 0 0 49 4194303 80 0 0 1 1 2 6",
    "9e63a93ba58cba76 7f 64 0 19 4194303 0 1 1 0 0 0 0 0",
    "9e63a93ba58cba76 7f 64 0 19 4194303 0 1 0 0 0 0 0 0",
    "41872958579b708f 1 4194303 0 0 0 0 0 0 0 0 0 0 0",
    "9e63a93ba58cba76 7f 64 0 0 4194303 0 1 1 0 0 0 0 0",
    "9e63a93ba58cba76 7f 64 0 0 4194303 0 1 0 0 0 0 0 0",
    "f0a8f4c84e860177 ff 1 1 0 4294967295 4194303 16 0 0 1 1 2 6",
    "f0a8f4c84e860177 ff 0 0 0 4294967295 4194303 16 0 0 1 1 2 6",
    "709a59f0212465f0 f 0 4194303 0 0 0 0 0 0 0 0 0 0",
    "709a59f0212465f0 f 19 4194303 0 0 0 0 0 0 0 0 0 0",
    "709a59f0212465f0 f 19 8191 0 0 0 0 0 0 0 0 0 0",
    "709a59f0212465f0 f 0 8191 0 0 0 0 0 0 0 0 0 0",
    "2f615c4b9e14a3 f 0 0 0 0 0 0 0 0 0 0 0 0",
    "e9f48556c2fdc37c 1f 32 0 0 1 1 0 0 0 1 1 2 7",
    "f0a8f4c84e860177 ff 0 0 0 49 4194303 0 0 0 1 1 0 6",
    "709a59f0212465f0 f 0 4194303 0 1 0 0 0 0 0 0 0 0",
    "f0a8f4c84e860177 ff 0 0 2 4294967295 4194303 0 0 0 1 1 0 6",
    "9e63a93ba58cba76 7f 64 0 19 4194303 0 0 1 0 0 0 0 0",
    "9e63a93ba58cba76 7f 64 0 19 4194303 0 0 0 0 0 0 0 0",
    "9e63a93ba58cba76 7f 64 0 0 4194303 0 0 1 0 0 0 0 0",
    "9e63a93ba58cba76 7f 64 0 0 4194303 0 0 0 0 0 0 0 0",
    "f0a8f4c84e860177 ff 0 0 0 4294967295 4194303 0 0 0 1 1 0 6",
};
