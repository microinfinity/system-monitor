#pragma once
/// @file global_menu_exporter.hpp
/// @brief Sovereign D-Bus Global Menu exporter (com.canonical.dbusmenu + com.canonical.AppMenu.Registrar)
///        directly over raw libdbus (dbus-1).

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sysmon {

enum class GlobalMenuAction : uint16_t {
    None = 0,
    FocusSearch,
    ClearSearch,
    IntervalFast,
    IntervalNormal,
    IntervalSlow,
    QuitApp,

    PageProcesses,
    PageCpu,
    PageMemory,
    PageNetwork,
    PageDisk,
    PageGpu,
    ToggleDarkMode,

    ScopeApps,
    ScopeMyProcesses,
    ScopeAllProcesses,
    SortByName,
    SortByCpu,
    SortByMemory,
    SortByPid,
    ProcessDetails,
    EndProcess,
    ForceQuitProcess,
};

struct GlobalMenuState {
    int current_page{0};
    bool gpu_available{false};
    int scope{1};
    int interval_ms{1000};
    bool dark_mode{false};
    std::string sort_column{"cpu"};
    bool has_selection{false};
    bool can_manage_selection{false};

    [[nodiscard]] bool operator==(const GlobalMenuState& o) const noexcept {
        return current_page == o.current_page &&
               gpu_available == o.gpu_available &&
               scope == o.scope &&
               interval_ms == o.interval_ms &&
               dark_mode == o.dark_mode &&
               sort_column == o.sort_column &&
               has_selection == o.has_selection &&
               can_manage_selection == o.can_manage_selection;
    }
};

class GlobalMenuExporter {
public:
    GlobalMenuExporter() = default;
    ~GlobalMenuExporter();

    GlobalMenuExporter(const GlobalMenuExporter&) = delete;
    GlobalMenuExporter& operator=(const GlobalMenuExporter&) = delete;

    /// Connects to the session D-Bus, exports /com/canonical/menu, and registers with AppMenu.Registrar.
    void start(const GlobalMenuState& initial_state);

    /// Unregisters and stops the background D-Bus worker thread cleanly.
    void stop();

    /// Updates menu checkmarks/enabled state (emits LayoutUpdated when changed).
    void sync_state(const GlobalMenuState& state);

    /// Drains queued menu item activations on the main GUI thread.
    [[nodiscard]] std::vector<GlobalMenuAction> take_pending_actions();

private:
    void worker_loop();

    std::atomic<bool> running_{false};
    std::atomic<bool> layout_dirty_{false};
    std::thread worker_;

    std::mutex state_mu_;
    GlobalMenuState state_{};
    uint32_t revision_{1};
    std::vector<GlobalMenuAction> pending_actions_;
};

} // namespace sysmon

