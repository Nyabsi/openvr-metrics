#include "AdrenoGpuMonitor.hpp"

#include <algorithm>
#include <fstream>
#include <limits>

AdrenoGpuMonitor::AdrenoGpuMonitor() : DrmGpuMonitor("msm")
{
    system_memory_ = 0;
}

auto AdrenoGpuMonitor::Initialize() -> bool
{
    if (!DrmGpuMonitor::Initialize())
        return false;

    std::ifstream file(proc_path_ / "meminfo");
    std::string key = {};
    size_t value = 0;

    while (file >> key >> value) {
        if (key == "MemTotal:") {
            system_memory_ = value * 1024ULL;
            break;
        }
        file.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }

    return true;
}

auto AdrenoGpuMonitor::EngineType(const std::string& engine) const -> std::string
{
    if (engine == "gpu")
        return "3D";
    return "";
}

auto AdrenoGpuMonitor::UpdateMemory(const DrmClient& client, [[maybe_unused]] const DrmDevice& device, VRAMInfo& memory) const -> void
{
    auto value = [&](const std::string& key) -> size_t {
        auto it = client.values.find(key);
        return it != client.values.end() ? static_cast<size_t>(it->second) : 0;
    };

    // purgeable buffers are only kept around by the driver for reuse.
    size_t resident = value("drm-resident-memory");
    size_t purgeable = value("drm-purgeable-memory");

    memory.shared_vram_usage += resident - std::min(purgeable, resident);
    memory.shared_available = system_memory_;
}
