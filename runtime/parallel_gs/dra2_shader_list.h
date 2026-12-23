#pragma once

#include "command_buffer.hpp"
#include "device.hpp"

#include <mutex>
#include <set>
#include <string>

// Compute shaders que o jogo usa (programa + constantes), para compilar todos
// antes de o jogo começar. Sem isto cada um é compilado na primeira vez em que
// é usado, no meio de um quadro: 0,1 a 0,25 s parado quando o cache do sistema
// está vazio (primeira execução depois de atualizar o macOS ou o programa).
// Precisa de patches/parallel_gs/0006.
class Dra2ShaderList
{
public:
    ~Dra2ShaderList();

    // Antes do primeiro shader: passa a anotar os que forem compilados em uso.
    void watch();

    // Depois de GSInterface::init: compila os da lista embutida e os do arquivo
    // em path (pode ser nullptr), e acrescenta a esse arquivo os novos.
    void compile(Vulkan::Device &device, const char *path);

private:
    static void record(void *self, const Vulkan::DeferredPipelineCompile &compile);

    std::mutex m_mutex;
    std::set<std::string> m_known;
    std::string m_path;
};
