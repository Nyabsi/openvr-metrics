#include "AdrenoGpuMonitor.hpp"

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
    auto resident = client.values.find("drm-resident-memory");
    if (resident != client.values.end())
        memory.shared_vram_usage += static_cast<size_t>(resident->second);

    memory.shared_available = system_memory_;
}
