#pragma once

#include "DrmGpuMonitor.hpp"

class AmdGpuMonitor : public DrmGpuMonitor {
public:
    explicit AmdGpuMonitor();

    auto Initialize() -> bool override;
protected:
    auto EngineType(const std::string& engine) const -> std::string override;
    auto UpdateMemory(const DrmClient& client, const DrmDevice& device, VRAMInfo& memory) const -> void override;
private:
    std::unordered_map<uint32_t, VRAMInfo> device_memory_;
};
