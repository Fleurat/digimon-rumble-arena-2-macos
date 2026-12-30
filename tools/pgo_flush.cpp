// Só entra no build com DRA2_PGO=generate (ver tools/macos_pgo.sh). O perfil do
// PGO só é gravado quando o processo sai por exit(), e o treino encerra o jogo
// com SIGTERM. O handler do sinal apenas acorda uma thread; é ela que grava,
// fora do contexto de sinal. __llvm_profile_write_file:
// https://clang.llvm.org/docs/SourceBasedCodeCoverage.html
#include <csignal>
#include <thread>
#include <unistd.h>

extern "C" int __llvm_profile_write_file(void);

namespace
{
    int g_wake[2];

    void onStopSignal(int)
    {
        const char byte = 1;
        (void)!write(g_wake[1], &byte, 1);
    }

    __attribute__((constructor)) void installProfileFlush()
    {
        if (pipe(g_wake) != 0)
        {
            return;
        }
        std::thread([]
                    {
                        char byte;
                        if (read(g_wake[0], &byte, 1) == 1)
                        {
                            __llvm_profile_write_file();
                            _exit(0);
                        }
                    })
            .detach();
        std::signal(SIGTERM, onStopSignal);
        std::signal(SIGINT, onStopSignal);
    }
}
