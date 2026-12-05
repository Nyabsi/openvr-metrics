#include "NvidiaGpuMonitor.hpp"

#include <algorithm>
#include <chrono>
#include <format>

#include <dlfcn.h>

#include <helper/ErrorHelper.h>

NvidiaGpuMonitor::NvidiaGpuMonitor()
{
    library_ = nullptr;
    devices_.clear();

    nvml_init_ = nullptr;
    nvml_shutdown_ = nullptr;
    nvml_error_string_ = nullptr;
    nvml_device_get_count_ = nullptr;
    nvml_device_get_handle_by_index_ = nullptr;
    nvml_device_get_memory_info_ = nullptr;
    nvml_device_get_process_utilization_ = nullptr;
    nvml_device_get_graphics_running_processes_ = nullptr;
    nvml_device_get_compute_running_processes_ = nullptr;
}

auto NvidiaGpuMonitor::Initialize() -> bool
{
    library_ = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
    if (library_ == nullptr)
        return false;

    auto load = [&](auto& function, const char* name) -> bool {
        function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(library_, name));
        return function != nullptr;
    };

    bool loaded =
        load(nvml_init_, "nvmlInit_v2") &&
        load(nvml_shutdown_, "nvmlShutdown") &&
        load(nvml_error_string_, "nvmlErrorString") &&
        load(nvml_device_get_count_, "nvmlDeviceGetCount_v2") &&
        load(nvml_device_get_handle_by_index_, "nvmlDeviceGetHandleByIndex_v2") &&
        load(nvml_device_get_memory_info_, "nvmlDeviceGetMemoryInfo") &&
        load(nvml_device_get_process_utilization_, "nvmlDeviceGetProcessUtilization") &&
        load(nvml_device_get_graphics_running_processes_, "nvmlDeviceGetGraphicsRunningProcesses_v3") &&
        load(nvml_device_get_compute_running_processes_, "nvmlDeviceGetComputeRunningProcesses_v3");

    nvmlReturn_t result = loaded ? nvml_init_() : NVML_ERROR_FUNCTION_NOT_FOUND;
    if (result != NVML_SUCCESS) {
        static bool reported = false;
        if (loaded && result != NVML_ERROR_DRIVER_NOT_LOADED && !reported) {
            reported = true;
            ErrorHelper::Show(std::format("Failed to initialize NVML, this means you will not be able to get GPU statistics, other systems continue to operate.\n\n{}", nvml_error_string_(result)));
        }

        dlclose(library_);
        library_ = nullptr;
        return false;
    }

    unsigned int device_count = 0;
    nvml_device_get_count_(&device_count);

    for (unsigned int i = 0; i < device_count; ++i) {
        NvidiaDevice device = {};
        if (nvml_device_get_handle_by_index_(i, &device.handle) != NVML_SUCCESS)
            continue;

        nvmlMemory_t memory = {};
        if (nvml_device_get_memory_info_(device.handle, &memory) == NVML_SUCCESS)
            device.memory_total = static_cast<size_t>(memory.total);

        devices_.push_back(device);
    }

    return !devices_.empty();
}

auto NvidiaGpuMonitor::Destroy() -> void
{
    devices_.clear();

    if (library_ != nullptr) {
        nvml_shutdown_();
        dlclose(library_);
        library_ = nullptr;
    }
}

auto NvidiaGpuMonitor::Update(std::unordered_map<uint32_t, ProcessInfo>& processes) -> void
{
    constexpr unsigned long long SAMPLE_LIFETIME = 3'000'000;

    unsigned long long now = static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count());

    for (uint32_t gpu_index = 0; gpu_index < devices_.size(); ++gpu_index) {
        auto& device = devices_[gpu_index];

        unsigned int sample_count = 0;
        nvmlReturn_t result = nvml_device_get_process_utilization_(device.handle, nullptr, &sample_count, device.last_sample_time);

        if (result == NVML_ERROR_INSUFFICIENT_SIZE && sample_count > 0) {
            std::vector<nvmlProcessUtilizationSample_t> samples(sample_count);
            result = nvml_device_get_process_utilization_(device.handle, samples.data(), &sample_count, device.last_sample_time);

            for (unsigned int i = 0; result == NVML_SUCCESS && i < sample_count; ++i) {
                device.samples[samples[i].pid] = samples[i];
                device.last_sample_time = std::max(device.last_sample_time, samples[i].timeStamp);
            }
        }

        std::erase_if(device.samples, [&](const auto& entry) {
            return entry.second.timeStamp + SAMPLE_LIFETIME < now;
        });

        std::unordered_map<uint32_t, size_t> memory_usage = {};

        for (auto get_running_processes : { nvml_device_get_graphics_running_processes_, nvml_device_get_compute_running_processes_ }) {
            unsigned int process_count = 0;
            result = get_running_processes(device.handle, &process_count, nullptr);

            if (result != NVML_ERROR_INSUFFICIENT_SIZE || process_count == 0)
                continue;

            process_count += 16;
            std::vector<nvmlProcessInfo_t> infos(process_count);
            result = get_running_processes(device.handle, &process_count, infos.data());

            for (unsigned int i = 0; result == NVML_SUCCESS && i < process_count; ++i) {
                if (infos[i].usedGpuMemory != static_cast<unsigned long long>(NVML_VALUE_NOT_AVAILABLE))
                    memory_usage[infos[i].pid] = std::max(memory_usage[infos[i].pid], static_cast<size_t>(infos[i].usedGpuMemory));
            }
        }

        for (auto& [pid, process] : processes) {
            auto sample = device.samples.find(pid);
            auto memory = memory_usage.find(pid);

            if (sample == device.samples.end() && memory == memory_usage.end())
                continue;

            auto& gpu = process.gpus[gpu_index];
            gpu.gpu_index = gpu_index;
            gpu.memory.dedicated_available = device.memory_total;

            if (memory != memory_usage.end())
                gpu.memory.dedicated_vram_usage = memory->second;

            if (sample != device.samples.end()) {
                AddEngineUtilization(gpu, "3D", static_cast<float>(sample->second.smUtil));
                AddEngineUtilization(gpu, "VideoEncode", static_cast<float>(sample->second.encUtil));
                AddEngineUtilization(gpu, "VideoDecode", static_cast<float>(sample->second.decUtil));
            }
        }
    }
}
