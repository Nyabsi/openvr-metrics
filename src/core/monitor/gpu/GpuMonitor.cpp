#include "GpuMonitor.hpp"

#include <algorithm>

#include <core/monitor/TaskMonitor.hpp>

auto GpuMonitor::AddEngineUtilization(GpuInfo& gpu, const std::string& engine_type, float utilization) -> void
{
    auto it = std::ranges::find_if(gpu.engines, [&](const auto& entry) {
        return entry.second.engine_type == engine_type;
    });

    if (it == gpu.engines.end()) {
        uint32_t engine_index = static_cast<uint32_t>(gpu.engines.size());
        it = gpu.engines.emplace(engine_index, GpuEngine{ engine_index, engine_type, 0.0f }).first;
    }

    it->second.utilization_percentage = std::min(it->second.utilization_percentage + utilization, 100.0f);
}
