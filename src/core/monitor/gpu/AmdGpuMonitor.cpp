#include "AmdGpuMonitor.hpp"

#include <fstream>

AmdGpuMonitor::AmdGpuMonitor() : DrmGpuMonitor("amdgpu")
{
    device_memory_.clear();
}

auto AmdGpuMonitor::Initialize() -> bool
{
    if (!DrmGpuMonitor::Initialize())
        return false;

    for (const auto& device : devices_) {
        VRAMInfo memory = {};
        std::ifstream(device.sysfs_path / "mem_info_vram_total") >> memory.dedicated_available;
        std::ifstream(device.sysfs_path / "mem_info_gtt_total") >> memory.shared_available;
        device_memory_[device.index] = memory;
    }

    return true;
}

auto AmdGpuMonitor::EngineType(const std::string& engine) const -> std::string
{
    if (engine == "gfx")
        return "3D";
    else if (engine == "compute")
        return "Compute";
    else if (engine == "enc" || engine == "enc_1")
        return "VideoEncode";
    else if (engine == "dec" || engine == "jpeg")
        return "VideoDecode";
    else if (engine == "vpe")
        return "VideoProcessing";
    return "";
}

auto AmdGpuMonitor::UpdateMemory(const DrmClient& client, const DrmDevice& device, VRAMInfo& memory) const -> void
{
    auto value = [&](const std::string& key) -> size_t {
        auto it = client.values.find(key);
        return it != client.values.end() ? static_cast<size_t>(it->second) : 0;
    };

    memory.dedicated_vram_usage += value("drm-memory-vram");
    memory.shared_vram_usage += value("drm-memory-gtt");

    auto total = device_memory_.find(device.index);
    if (total != device_memory_.end()) {
        memory.dedicated_available = total->second.dedicated_available;
        memory.shared_available = total->second.shared_available;
    }
}
