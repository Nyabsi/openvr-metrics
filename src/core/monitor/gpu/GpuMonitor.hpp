#pragma once

#include <stdint.h>
#include <string>
#include <unordered_map>

struct GpuInfo;
struct ProcessInfo;

class GpuMonitor {
public:
    virtual ~GpuMonitor() = default;

    virtual auto Initialize() -> bool = 0;
    virtual auto Destroy() -> void = 0;
    virtual auto Update(std::unordered_map<uint32_t, ProcessInfo>& processes) -> void = 0;
protected:
    static auto AddEngineUtilization(GpuInfo& gpu, const std::string& engine_type, float utilization) -> void;
};
