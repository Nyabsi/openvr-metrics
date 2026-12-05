#pragma once

#include <vector>

#include <nvml.h>

#include <core/monitor/TaskMonitor.hpp>

struct NvidiaDevice {
    nvmlDevice_t handle;
    size_t memory_total;
    unsigned long long last_sample_time;
    std::unordered_map<uint32_t, nvmlProcessUtilizationSample_t> samples;
};

class NvidiaGpuMonitor : public GpuMonitor {
public:
    explicit NvidiaGpuMonitor();

    auto Initialize() -> bool override;
    auto Destroy() -> void override;
    auto Update(std::unordered_map<uint32_t, ProcessInfo>& processes) -> void override;
private:
    void* library_;
    std::vector<NvidiaDevice> devices_;

    decltype(&nvmlInit_v2) nvml_init_;
    decltype(&nvmlShutdown) nvml_shutdown_;
    decltype(&nvmlErrorString) nvml_error_string_;
    decltype(&nvmlDeviceGetCount_v2) nvml_device_get_count_;
    decltype(&nvmlDeviceGetHandleByIndex_v2) nvml_device_get_handle_by_index_;
    decltype(&nvmlDeviceGetMemoryInfo) nvml_device_get_memory_info_;
    decltype(&nvmlDeviceGetProcessUtilization) nvml_device_get_process_utilization_;
    decltype(&nvmlDeviceGetGraphicsRunningProcesses_v3) nvml_device_get_graphics_running_processes_;
    decltype(&nvmlDeviceGetComputeRunningProcesses_v3) nvml_device_get_compute_running_processes_;
};
