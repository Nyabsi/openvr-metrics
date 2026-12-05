#include "DashboardOverlay.h"

#include <algorithm>
#include <chrono>

#ifdef __linux
#include <signal.h>
#endif

#include <SDL3/SDL.h>

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <extension/ImGui/backends/imgui_impl_openvr.h>

#include <config.hpp>
#include <helper/ErrorHelper.h>

#define OVERLAY_KEY     "steam.overlay.4361360"
#define OVERLAY_NAME    "Dashboard Overlay"
#define OVERLAY_WIDTH   1600
#define OVERLAY_HEIGHT  900

struct CachedProcessRow
{
    uint32_t    pid;
    ProcessInfo info;
    GpuInfo     gpu;
};

static std::vector<CachedProcessRow> g_cached_rows;
static bool g_rows_dirty = true;
static bool g_was_visible = false;
static ImGuiTableSortSpecs g_cached_sort = {};
static std::chrono::steady_clock::time_point g_last_update;


DashboardOverlay::DashboardOverlay() : Overlay(OVERLAY_KEY, OVERLAY_NAME, vr::VROverlayType_Dashboard, OVERLAY_WIDTH, OVERLAY_HEIGHT)
{
    try {
        std::string thumbnail_path = {};
        thumbnail_path += SDL_GetCurrentDirectory();
        thumbnail_path += "icon.png";
        this->SetThumbnail(thumbnail_path);

        this->SetInputMethod(vr::VROverlayInputMethod_Mouse);
        this->SetWidth(3.0f);

        this->EnableFlag(vr::VROverlayFlags_SendVRDiscreteScrollEvents);
        this->EnableFlag(vr::VROverlayFlags_EnableClickStabilization);
    }
    catch (const std::exception& ex) {
        ErrorHelper::Show(std::format("Failed to initialize the overlay.\nReason: {}", ex.what()));
        std::exit(EXIT_FAILURE);
    }

    task_monitor_.Initialize();

    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(2.0f);
    style.FontScaleDpi = 2.0f;

    g_last_update = std::chrono::steady_clock::now();
}

auto DashboardOverlay::Render()-> bool
{
    if (!Overlay::Render())
        return false;

    if (!this->IsVisible())
        return false;

    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplOpenVR_NewFrame();
    ImGui::NewFrame();

    ImGuiIO& io = ImGui::GetIO();
    ImVec2 pos(io.DisplaySize.x, io.DisplaySize.y);

    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Once);
    ImGui::SetNextWindowSize(pos, ImGuiCond_Always);

    ImGui::Begin("OpenVR Metrics", nullptr,
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoMove);

    ImGui::BeginChild("process_list_scroller", ImVec2(0, 0), false,
        ImGuiWindowFlags_HorizontalScrollbar);

    ImGuiTableFlags flags =
        ImGuiTableFlags_Borders |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_Resizable |
        ImGuiTableFlags_Hideable |
        ImGuiTableFlags_SizingStretchProp |
        ImGuiTableFlags_Sortable;

    if (ImGui::BeginTable("process_list", 9, flags))
    {
        ImGui::TableSetupColumn("PID");
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_DefaultSort);
        ImGui::TableSetupColumn("CPU %");
        ImGui::TableSetupColumn("GPU %");
        ImGui::TableSetupColumn("Video %");
#ifdef __aarch64__
        ImGui::TableSetupColumn("D-VRAM", ImGuiTableColumnFlags_Disabled);
        ImGui::TableSetupColumn("VRAM");
#else
        ImGui::TableSetupColumn("D-VRAM");
        ImGui::TableSetupColumn("S-VRAM");
#endif
        ImGui::TableSetupColumn("RAM");
        ImGui::TableSetupColumn("Actions");
        ImGui::TableHeadersRow();

        ImGuiTableSortSpecs* sort_specs = ImGui::TableGetSortSpecs();

        bool sort_changed =
            sort_specs &&
            (g_cached_sort.SpecsCount != sort_specs->SpecsCount ||
                memcmp(&g_cached_sort, sort_specs, sizeof(ImGuiTableSortSpecs)) != 0);

        if (g_rows_dirty || sort_changed)
        {
            g_cached_rows.clear();
            g_cached_rows.reserve(task_monitor_.Processes().size());

            for (auto& [pid, info] : task_monitor_.Processes())
            {
                g_cached_rows.push_back({
                    pid,
                    info,
                    getCurrentlyUsedGpu(info)
                    });
            }

            if (sort_specs && sort_specs->SpecsCount > 0)
            {
                const auto& s = sort_specs->Specs[0];

                auto compare = [](const auto& a, const auto& b) -> int {
                    return (a > b) - (a < b);
                };

                std::sort(g_cached_rows.begin(), g_cached_rows.end(),
                    [&](const CachedProcessRow& a,
                        const CachedProcessRow& b)
                    {
                        int name_order = SDL_strcasecmp(a.info.process_name.c_str(), b.info.process_name.c_str());
                        int order = 0;

                        switch (s.ColumnIndex)
                        {
                        case 0: order = compare(a.pid, b.pid); break;
                        case 1: order = name_order; break;
                        case 2: order = compare(a.info.cpu.total_cpu_usage, b.info.cpu.total_cpu_usage); break;
                        case 3: order = compare(gpuPercentage(a.gpu), gpuPercentage(b.gpu)); break;
                        case 4: order = compare(gpuVideoPercentage(a.gpu), gpuVideoPercentage(b.gpu)); break;
                        case 5: order = compare(a.gpu.memory.dedicated_vram_usage, b.gpu.memory.dedicated_vram_usage); break;
                        case 6: order = compare(a.gpu.memory.shared_vram_usage, b.gpu.memory.shared_vram_usage); break;
                        case 7: order = compare(a.info.memory_usage, b.info.memory_usage); break;
                        }

                        if (order != 0)
                            return s.SortDirection == ImGuiSortDirection_Ascending ? order < 0 : order > 0;

                        if (name_order != 0)
                            return name_order < 0;

                        return a.pid < b.pid;
                    });
            }

            if (sort_specs)
                g_cached_sort = *sort_specs;

            g_rows_dirty = false;
        }

        for (auto& row : g_cached_rows)
        {
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%u", row.pid);

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%s", row.info.process_name.c_str());

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.1f %%", row.info.cpu.total_cpu_usage);

            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%.1f %%", gpuPercentage(row.gpu));

            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%.1f %%", gpuVideoPercentage(row.gpu));

            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%.0f MB",
                row.gpu.memory.dedicated_vram_usage / (1000.0f * 1000.0f));

            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%.0f MB",
                row.gpu.memory.shared_vram_usage / (1000.0f * 1000.0f));

            ImGui::TableSetColumnIndex(7);
            ImGui::Text("%.0f MB",
                row.info.memory_usage / (1024.0f * 1024.0f));

            ImGui::TableSetColumnIndex(8);
            ImGui::PushID(row.pid);
            if (ImGui::Button("Kill"))
            {
#ifdef __linux
                kill(row.pid, SIGTERM);
#else
                HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, row.pid);
                if (process)
                {
                    TerminateProcess(process, 0);
                    CloseHandle(process);
                }
#endif
            }
            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::End();
    ImGui::Render();

    return true;
}

auto DashboardOverlay::Update() -> void
{
    Overlay::Update();

    if (!this->IsVisible()) {
        g_was_visible = false;
        return;
    }

    if (!g_was_visible) {
        settings_.Load();
        g_was_visible = true;
    }

    auto update_interval = std::chrono::duration<float>(settings_.StatsUpdateInterval());
    auto now = std::chrono::steady_clock::now();

    if (now - g_last_update > update_interval)
    {
        task_monitor_.Update();
        g_rows_dirty = true;
        g_last_update = now;
    }
}


auto DashboardOverlay::Destroy() -> void
{
    task_monitor_.Destroy();
}