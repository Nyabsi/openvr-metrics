#pragma once

#include "DrmGpuMonitor.hpp"

class AdrenoGpuMonitor : public DrmGpuMonitor {
public:
    explicit AdrenoGpuMonitor();

    auto Initialize() -> bool override;
protected:
    auto EngineType(const std::string& engine) const -> std::string override;
    auto UpdateMemory(const DrmClient& client, const DrmDevice& device, VRAMInfo& memory) const -> void override;
private:
    size_t system_memory_;
};
