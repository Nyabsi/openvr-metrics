#pragma once

#include <chrono>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include <core/monitor/TaskMonitor.hpp>

struct DrmDevice {
    uint32_t index;
    std::string pdev;
    std::filesystem::path sysfs_path;
};

// one open DRM file of a process, as described by /proc/<pid>/fdinfo/<fd>
struct DrmClient {
    std::string pdev;
    std::unordered_map<std::string, uint64_t> engines;  // busy time in nanoseconds
    std::unordered_map<std::string, uint64_t> values;   // every other numeric key, sizes are in bytes
};

// https://docs.kernel.org/gpu/drm-usage-stats.html
class DrmGpuMonitor : public GpuMonitor {
public:
    explicit DrmGpuMonitor(const std::string& driver);

    auto Initialize() -> bool override;
    auto Destroy() -> void override;
    auto Update(std::unordered_map<uint32_t, ProcessInfo>& processes) -> void override;
protected:
    virtual auto EngineType(const std::string& engine) const -> std::string = 0;
    virtual auto UpdateMemory(const DrmClient& client, const DrmDevice& device, VRAMInfo& memory) const -> void = 0;

    auto FindDrmFiles(uint32_t pid) const -> std::vector<std::string>;
    auto ReadClients(uint32_t pid, const std::vector<std::string>& drm_files) const -> std::unordered_map<std::string, DrmClient>;

    std::string driver_;
    std::filesystem::path proc_path_;
    std::vector<DrmDevice> devices_;
private:
    static constexpr uint32_t DrmMajor = 226;
    static constexpr uint32_t RescanInterval = 8;

    uint32_t update_count_;
    std::unordered_map<uint32_t, std::vector<std::string>> drm_files_;
    std::unordered_map<std::string, uint64_t> last_engine_times_;
    std::chrono::time_point<std::chrono::steady_clock> last_update_time_;
};
