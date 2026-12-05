#include "DrmGpuMonitor.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include <drm/drm.h>

DrmGpuMonitor::DrmGpuMonitor(const std::string& driver)
{
    driver_ = driver;
    proc_path_ = "/proc";
    devices_.clear();
    update_count_ = 0;
    drm_files_.clear();
    last_engine_times_.clear();
    last_update_time_ = {};
}

auto DrmGpuMonitor::Initialize() -> bool
{
    std::vector<std::string> nodes = {};
    std::error_code error = {};

    for (const auto& entry : std::filesystem::directory_iterator("/dev/dri", error)) {
        std::string name = entry.path().filename().string();
        if (name.rfind("renderD", 0) == 0)
            nodes.push_back(name);
    }

    std::ranges::sort(nodes);

    for (const auto& node : nodes) {
        int fd = open(("/dev/dri/" + node).c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;

        char name[64] = {};
        drm_version version = {};
        version.name = name;
        version.name_len = sizeof(name) - 1;

        int result = ioctl(fd, DRM_IOCTL_VERSION, &version);
        close(fd);

        if (result != 0 || driver_ != name)
            continue;

        DrmDevice device = {};
        device.index = static_cast<uint32_t>(devices_.size());
        device.sysfs_path = std::filesystem::path("/sys/class/drm") / node / "device";
        device.pdev = std::filesystem::canonical(device.sysfs_path, error).filename().string();

        devices_.push_back(device);
    }

    return !devices_.empty();
}

auto DrmGpuMonitor::Destroy() -> void
{
    devices_.clear();
    drm_files_.clear();
    last_engine_times_.clear();
}

auto DrmGpuMonitor::Update(std::unordered_map<uint32_t, ProcessInfo>& processes) -> void
{
    auto now = std::chrono::steady_clock::now();
    double elapsed_ns = std::chrono::duration<double, std::nano>(now - last_update_time_).count();
    bool first = (last_update_time_ == std::chrono::time_point<std::chrono::steady_clock>{});

    std::unordered_map<std::string, uint64_t> engine_times = {};
    std::unordered_map<uint32_t, std::vector<std::string>> drm_files = {};

    for (auto& [pid, process] : processes) {
        auto known = drm_files_.find(pid);
        if (known == drm_files_.end() || pid % RescanInterval == update_count_ % RescanInterval)
            drm_files[pid] = FindDrmFiles(pid);
        else
            drm_files[pid] = std::move(known->second);

        for (const auto& [client_id, client] : ReadClients(pid, drm_files[pid])) {
            auto device = std::ranges::find_if(devices_, [&](const DrmDevice& candidate) {
                return client.pdev.empty() || candidate.pdev == client.pdev;
            });

            if (device == devices_.end())
                continue;

            auto& gpu = process.gpus[device->index];
            gpu.gpu_index = device->index;

            for (const auto& [engine, busy_ns] : client.engines) {
                std::string key = std::format("{}/{}/{}", pid, client_id, engine);
                auto last = last_engine_times_.find(key);

                uint64_t last_busy_ns = (last != last_engine_times_.end()) ? last->second : busy_ns;
                engine_times[key] = std::max(busy_ns, last_busy_ns);

                float utilization = 0.0f;
                if (!first && elapsed_ns > 0.0 && busy_ns > last_busy_ns)
                    utilization = static_cast<float>(static_cast<double>(busy_ns - last_busy_ns) / elapsed_ns * 100.0);

                std::string engine_type = EngineType(engine);
                if (!engine_type.empty())
                    AddEngineUtilization(gpu, engine_type, utilization);
            }

            UpdateMemory(client, *device, gpu.memory);
        }
    }

    drm_files_ = std::move(drm_files);
    last_engine_times_ = std::move(engine_times);
    last_update_time_ = now;
    update_count_++;
}

auto DrmGpuMonitor::FindDrmFiles(uint32_t pid) const -> std::vector<std::string>
{
    std::vector<std::string> drm_files = {};
    std::error_code error = {};

    for (const auto& entry : std::filesystem::directory_iterator(proc_path_ / std::to_string(pid) / "fd", error)) {
        struct stat status = {};
        if (stat(entry.path().c_str(), &status) == 0 && S_ISCHR(status.st_mode) && major(status.st_rdev) == DrmMajor)
            drm_files.push_back(entry.path().filename().string());
    }

    return drm_files;
}

auto DrmGpuMonitor::ReadClients(uint32_t pid, const std::vector<std::string>& drm_files) const -> std::unordered_map<std::string, DrmClient>
{
    std::unordered_map<std::string, DrmClient> clients = {};

    for (const auto& drm_file : drm_files) {
        std::ifstream file(proc_path_ / std::to_string(pid) / "fdinfo" / drm_file);
        if (!file.is_open())
            continue;

        DrmClient client = {};
        std::string driver = {};
        std::string client_id = drm_file;
        std::string line = {};

        while (std::getline(file, line)) {
            size_t separator = line.find(':');
            if (separator == std::string::npos)
                continue;

            std::string key = line.substr(0, separator);
            std::istringstream stream(line.substr(separator + 1));

            if (key == "drm-driver") {
                stream >> driver;
            }
            else if (key == "drm-pdev") {
                stream >> client.pdev;
            }
            else if (key == "drm-client-id") {
                stream >> client_id;
            }
            else {
                uint64_t value = 0;
                std::string unit = {};

                if (!(stream >> value))
                    continue;

                stream >> unit;

                if (unit == "KiB")
                    value *= 1024ULL;
                else if (unit == "MiB")
                    value *= 1024ULL * 1024ULL;

                if (key.rfind("drm-engine-", 0) == 0 && key.rfind("drm-engine-capacity-", 0) != 0)
                    client.engines[key.substr(11)] = value;
                else
                    client.values[key] = value;
            }
        }

        if (driver != driver_)
            continue;

        clients.emplace(client.pdev + "/" + client_id, std::move(client));
    }

    return clients;
}
