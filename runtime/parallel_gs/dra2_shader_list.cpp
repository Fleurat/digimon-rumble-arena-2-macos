#include "dra2_shader_list.h"
#include "dra2_shader_seed.h"

#include "thread_id.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <thread>
#include <vector>

namespace
{
// Uma linha: hash do programa, máscara, 8 constantes, controle de subgrupo
// (ligado, grupo cheio, mínimo e máximo em log2).
constexpr const char *kFormat = "%llx %x %u %u %u %u %u %u %u %u %u %u %u %u";
constexpr unsigned kConstants = 8;
}

Dra2ShaderList::~Dra2ShaderList()
{
    Vulkan::CommandBuffer::set_sync_compile_hook(nullptr, nullptr);
}

void Dra2ShaderList::watch()
{
    Vulkan::CommandBuffer::set_sync_compile_hook(&Dra2ShaderList::record, this);
}

void Dra2ShaderList::record(void *self, const Vulkan::DeferredPipelineCompile &compile)
{
    auto &list = *static_cast<Dra2ShaderList *>(self);
    const auto &state = compile.static_state.state;
    const auto &constants = compile.potential_static_state;
    unsigned value[kConstants];
    for (unsigned i = 0; i < kConstants; i++)
        value[i] = (constants.spec_constant_mask & (1u << i)) ? constants.spec_constants[i] : 0;
    const bool control = state.subgroup_control_size;
    char line[256];
    std::snprintf(line, sizeof(line), kFormat, static_cast<unsigned long long>(compile.program->get_hash()),
                  unsigned(constants.spec_constant_mask), value[0], value[1], value[2], value[3], value[4],
                  value[5], value[6], value[7], unsigned(control),
                  control ? unsigned(state.subgroup_full_group) : 0u,
                  control ? unsigned(state.subgroup_minimum_size_log2) : 0u,
                  control ? unsigned(state.subgroup_maximum_size_log2) : 0u);

    std::lock_guard<std::mutex> lock(list.m_mutex);
    if (list.m_known.insert(line).second && !list.m_path.empty())
        std::ofstream(list.m_path, std::ios::app) << line << '\n';
}

void Dra2ShaderList::compile(Vulkan::Device &device, const char *path)
{
    const auto start = std::chrono::steady_clock::now();
    std::vector<std::string> lines(kShaderSeed.begin(), kShaderSeed.end());
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_path = path ? path : "";
        std::ifstream file(m_path);
        for (std::string line; std::getline(file, line);)
            lines.push_back(line);
    }

    std::vector<Vulkan::DeferredPipelineCompile> tasks;
    for (const std::string &line : lines)
    {
        unsigned long long hash = 0;
        unsigned mask = 0, value[kConstants] = {}, control = 0, full = 0, low = 0, high = 0;
        if (std::sscanf(line.c_str(), kFormat, &hash, &mask, &value[0], &value[1], &value[2], &value[3],
                        &value[4], &value[5], &value[6], &value[7], &control, &full, &low, &high) != 14 ||
            mask > 0xff || low > 7 || high > 7)
            continue;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_known.insert(line).second)
                continue;
        }
        // Programas de outra versão dos shaders não são encontrados.
        Vulkan::Program *program = device.find_program(hash);
        if (!program)
            continue;
        auto cmd = device.request_command_buffer();
        cmd->set_program(program);
        cmd->set_specialization_constant_mask(mask);
        for (unsigned i = 0; i < kConstants; i++)
            if (mask & (1u << i))
                cmd->set_specialization_constant(i, uint32_t(value[i]));
        cmd->enable_subgroup_size_control(control != 0);
        if (control)
            cmd->set_subgroup_size_log2(full != 0, uint8_t(low), uint8_t(high));
        Vulkan::DeferredPipelineCompile task = {};
        cmd->extract_pipeline_state(task);
        device.submit_discard(cmd);
        tasks.push_back(task);
    }

    std::atomic<size_t> next{0};
    std::vector<std::thread> threads;
    const unsigned count = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned t = 0; t < count; t++)
        threads.emplace_back([&] {
            Util::register_thread_index(0);
            for (size_t i; (i = next++) < tasks.size();)
                Vulkan::CommandBuffer::build_compute_pipeline(&device, tasks[i],
                                                              Vulkan::CommandBuffer::CompileMode::AsyncThread);
        });
    for (auto &thread : threads)
        thread.join();

    std::fprintf(stderr, "[dra2-gs] %zu shaders preparados em %.0f ms\n", tasks.size(),
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}
