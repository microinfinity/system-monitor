/// @file global_menu_exporter.cpp
/// @brief Sovereign D-Bus Global Menu exporter for System Monitor (com.canonical.dbusmenu).

#include "global_menu_exporter.hpp"

#ifdef SYSMON_HAS_DBUS
#include <dbus/dbus.h>
#endif

#include <cstring>
#include <string>
#include <vector>

namespace sysmon {

#ifdef SYSMON_HAS_DBUS

namespace {

constexpr const char* kMenuPath = "/com/canonical/menu";
constexpr const char* kMenuIface = "com.canonical.dbusmenu";
constexpr const char* kRegistrarService = "com.canonical.AppMenu.Registrar";
constexpr const char* kRegistrarPath = "/com/canonical/AppMenu/Registrar";
constexpr const char* kRegistrarIface = "com.canonical.AppMenu.Registrar";

constexpr const char* kIntrospectXml =
    "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\"\n"
    " \"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
    "<node>\n"
    "  <interface name=\"com.canonical.dbusmenu\">\n"
    "    <method name=\"GetLayout\">\n"
    "      <arg name=\"parentId\" type=\"i\" direction=\"in\"/>\n"
    "      <arg name=\"recursionDepth\" type=\"i\" direction=\"in\"/>\n"
    "      <arg name=\"propertyNames\" type=\"as\" direction=\"in\"/>\n"
    "      <arg name=\"revision\" type=\"u\" direction=\"out\"/>\n"
    "      <arg name=\"layout\" type=\"(ia{sv}av)\" direction=\"out\"/>\n"
    "    </method>\n"
    "    <method name=\"AboutToShow\">\n"
    "      <arg name=\"id\" type=\"i\" direction=\"in\"/>\n"
    "      <arg name=\"needUpdate\" type=\"b\" direction=\"out\"/>\n"
    "    </method>\n"
    "    <method name=\"Event\">\n"
    "      <arg name=\"id\" type=\"i\" direction=\"in\"/>\n"
    "      <arg name=\"eventId\" type=\"s\" direction=\"in\"/>\n"
    "      <arg name=\"data\" type=\"v\" direction=\"in\"/>\n"
    "      <arg name=\"timestamp\" type=\"u\" direction=\"in\"/>\n"
    "    </method>\n"
    "    <property name=\"Version\" type=\"u\" access=\"read\"/>\n"
    "    <signal name=\"LayoutUpdated\">\n"
    "      <arg name=\"revision\" type=\"u\"/>\n"
    "      <arg name=\"parent\" type=\"i\"/>\n"
    "    </signal>\n"
    "  </interface>\n"
    "  <interface name=\"org.freedesktop.DBus.Introspectable\">\n"
    "    <method name=\"Introspect\">\n"
    "      <arg name=\"xml_data\" type=\"s\" direction=\"out\"/>\n"
    "    </method>\n"
    "  </interface>\n"
    "  <interface name=\"org.freedesktop.DBus.Properties\">\n"
    "    <method name=\"Get\">\n"
    "      <arg name=\"interface\" type=\"s\" direction=\"in\"/>\n"
    "      <arg name=\"property\" type=\"s\" direction=\"in\"/>\n"
    "      <arg name=\"value\" type=\"v\" direction=\"out\"/>\n"
    "    </method>\n"
    "  </interface>\n"
    "</node>\n";

struct MenuNode {
    int32_t id{0};
    std::string label;
    std::vector<std::string> shortcut_tokens;
    GlobalMenuAction action{GlobalMenuAction::None};
    bool separator{false};
    bool enabled{true};
    bool is_checkmark{false};
    bool checked{false};
    std::vector<MenuNode> children;
};

MenuNode make_item(int32_t id, std::string label, GlobalMenuAction act,
                   std::vector<std::string> shortcut = {},
                   bool enabled = true,
                   bool is_check = false, bool checked = false) {
    MenuNode n;
    n.id = id;
    n.label = std::move(label);
    n.action = act;
    n.shortcut_tokens = std::move(shortcut);
    n.enabled = enabled;
    n.is_checkmark = is_check;
    n.checked = checked;
    return n;
}

MenuNode make_sep(int32_t id) {
    MenuNode n;
    n.id = id;
    n.separator = true;
    return n;
}

MenuNode make_sub(int32_t id, std::string label, std::vector<MenuNode> kids) {
    MenuNode n;
    n.id = id;
    n.label = std::move(label);
    n.children = std::move(kids);
    return n;
}

MenuNode build_menu_tree(const GlobalMenuState& st) {
    using A = GlobalMenuAction;
    MenuNode root;
    root.id = 0;

    // 1. Monitor
    root.children.push_back(make_sub(1, "Monitor", {
        make_item(101, "Search Processes", A::FocusSearch,    {"Control", "F"}),
        make_item(102, "Clear Search",     A::ClearSearch),
        make_sep(190),
        make_item(103, "Update Fast (0.5s)",   A::IntervalFast,   {}, true, true, st.interval_ms <= 500),
        make_item(104, "Update Normal (1.0s)", A::IntervalNormal, {}, true, true, st.interval_ms > 500 && st.interval_ms <= 1000),
        make_item(105, "Update Slow (2.0s)",   A::IntervalSlow,   {}, true, true, st.interval_ms > 1000),
        make_sep(191),
        make_item(106, "Quit", A::QuitApp, {"Control", "Q"}),
    }));

    // 2. View
    root.children.push_back(make_sub(2, "View", {
        make_item(201, "Processes", A::PageProcesses, {"Control", "1"}, true, true, st.current_page == 0),
        make_item(202, "CPU",       A::PageCpu,       {"Control", "2"}, true, true, st.current_page == 1),
        make_item(203, "Memory",    A::PageMemory,    {"Control", "3"}, true, true, st.current_page == 2),
        make_item(204, "Network",   A::PageNetwork,   {"Control", "4"}, true, true, st.current_page == 3),
        make_item(205, "Disk",      A::PageDisk,      {"Control", "5"}, true, true, st.current_page == 4),
        make_item(206, "GPU",       A::PageGpu,       {"Control", "6"}, st.gpu_available, true, st.current_page == 5),
        make_sep(290),
        make_item(207, "Dark Mode", A::ToggleDarkMode, {}, true, true, st.dark_mode),
    }));

    // 3. Processes
    root.children.push_back(make_sub(3, "Processes", {
        make_item(301, "Applications",  A::ScopeApps,         {}, true, true, st.scope == 0),
        make_item(302, "My Processes",  A::ScopeMyProcesses,  {}, true, true, st.scope == 1),
        make_item(303, "All Processes", A::ScopeAllProcesses, {}, true, true, st.scope == 2),
        make_sep(390),
        make_item(304, "Sort by Name",   A::SortByName,   {}, true, true, st.sort_column == "name"),
        make_item(305, "Sort by CPU",    A::SortByCpu,    {}, true, true, st.sort_column == "cpu"),
        make_item(306, "Sort by Memory", A::SortByMemory, {}, true, true, st.sort_column == "memory"),
        make_item(307, "Sort by PID",    A::SortByPid,    {}, true, true, st.sort_column == "pid"),
        make_sep(391),
        make_item(308, "Process Details",    A::ProcessDetails,   {}, st.has_selection),
        make_item(309, "End Process",        A::EndProcess,       {}, st.can_manage_selection),
        make_item(310, "Force Quit Process", A::ForceQuitProcess, {}, st.can_manage_selection),
    }));

    return root;
}

const MenuNode* find_node(const MenuNode& node, int32_t id) {
    if (node.id == id) return &node;
    for (const auto& c : node.children) {
        if (const MenuNode* found = find_node(c, id)) return found;
    }
    return nullptr;
}

void append_dict_string(DBusMessageIter* dict, const char* key, const char* val) {
    DBusMessageIter entry, var;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "s", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_STRING, &val);
    dbus_message_iter_close_container(&entry, &var);
    dbus_message_iter_close_container(dict, &entry);
}

void append_dict_bool(DBusMessageIter* dict, const char* key, bool val) {
    DBusMessageIter entry, var;
    dbus_bool_t b = val ? TRUE : FALSE;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "b", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_BOOLEAN, &b);
    dbus_message_iter_close_container(&entry, &var);
    dbus_message_iter_close_container(dict, &entry);
}

void append_dict_int32(DBusMessageIter* dict, const char* key, int32_t val) {
    DBusMessageIter entry, var;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "i", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_INT32, &val);
    dbus_message_iter_close_container(&entry, &var);
    dbus_message_iter_close_container(dict, &entry);
}

void append_dict_shortcut(DBusMessageIter* dict, const std::vector<std::string>& tokens) {
    if (tokens.empty()) return;
    DBusMessageIter entry, var, outer, inner;
    const char* key = "shortcut";
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "aas", &var);
    dbus_message_iter_open_container(&var, DBUS_TYPE_ARRAY, "as", &outer);
    dbus_message_iter_open_container(&outer, DBUS_TYPE_ARRAY, "s", &inner);
    for (const auto& t : tokens) {
        const char* s = t.c_str();
        dbus_message_iter_append_basic(&inner, DBUS_TYPE_STRING, &s);
    }
    dbus_message_iter_close_container(&outer, &inner);
    dbus_message_iter_close_container(&var, &outer);
    dbus_message_iter_close_container(&entry, &var);
    dbus_message_iter_close_container(dict, &entry);
}

void append_menu_node(DBusMessageIter* out, const MenuNode& node, int depth) {
    DBusMessageIter st, dict, kids;
    dbus_message_iter_open_container(out, DBUS_TYPE_STRUCT, nullptr, &st);
    dbus_message_iter_append_basic(&st, DBUS_TYPE_INT32, &node.id);

    dbus_message_iter_open_container(&st, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (node.separator) {
        append_dict_string(&dict, "type", "separator");
        append_dict_bool(&dict, "visible", true);
    } else if (node.id != 0) {
        append_dict_string(&dict, "label", node.label.c_str());
        append_dict_bool(&dict, "enabled", node.enabled);
        append_dict_bool(&dict, "visible", true);
        if (!node.children.empty()) {
            append_dict_string(&dict, "children-display", "submenu");
        }
        if (node.is_checkmark) {
            append_dict_string(&dict, "toggle-type", "checkmark");
            append_dict_int32(&dict, "toggle-state", node.checked ? 1 : 0);
        }
        append_dict_shortcut(&dict, node.shortcut_tokens);
    } else {
        append_dict_string(&dict, "children-display", "submenu");
    }
    dbus_message_iter_close_container(&st, &dict);

    dbus_message_iter_open_container(&st, DBUS_TYPE_ARRAY, "v", &kids);
    if (depth != 0) {
        const int next_depth = (depth < 0) ? -1 : (depth - 1);
        for (const auto& child : node.children) {
            DBusMessageIter child_var;
            dbus_message_iter_open_container(&kids, DBUS_TYPE_VARIANT, "(ia{sv}av)", &child_var);
            append_menu_node(&child_var, child, next_depth);
            dbus_message_iter_close_container(&kids, &child_var);
        }
    }
    dbus_message_iter_close_container(&st, &kids);
    dbus_message_iter_close_container(out, &st);
}

void register_with_registrar(DBusConnection* conn) {
    if (!conn) return;
    DBusMessage* msg = dbus_message_new_method_call(
        kRegistrarService, kRegistrarPath, kRegistrarIface, "RegisterWindow");
    if (!msg) return;
    uint32_t win_id = 0;
    const char* path = kMenuPath;
    dbus_message_append_args(msg,
                             DBUS_TYPE_UINT32, &win_id,
                             DBUS_TYPE_OBJECT_PATH, &path,
                             DBUS_TYPE_INVALID);
    dbus_connection_send(conn, msg, nullptr);
    dbus_message_unref(msg);
    dbus_connection_flush(conn);
}

void unregister_from_registrar(DBusConnection* conn) {
    if (!conn) return;
    DBusMessage* msg = dbus_message_new_method_call(
        kRegistrarService, kRegistrarPath, kRegistrarIface, "UnregisterWindow");
    if (!msg) return;
    uint32_t win_id = 0;
    dbus_message_append_args(msg, DBUS_TYPE_UINT32, &win_id, DBUS_TYPE_INVALID);
    dbus_connection_send(conn, msg, nullptr);
    dbus_message_unref(msg);
    dbus_connection_flush(conn);
}

void emit_layout_updated(DBusConnection* conn, uint32_t rev) {
    if (!conn) return;
    DBusMessage* sig = dbus_message_new_signal(kMenuPath, kMenuIface, "LayoutUpdated");
    if (!sig) return;
    int32_t parent_id = 0;
    dbus_message_append_args(sig,
                             DBUS_TYPE_UINT32, &rev,
                             DBUS_TYPE_INT32, &parent_id,
                             DBUS_TYPE_INVALID);
    dbus_connection_send(conn, sig, nullptr);
    dbus_message_unref(sig);
    dbus_connection_flush(conn);
}

struct HandlerCtx {
    std::mutex* state_mu{nullptr};
    GlobalMenuState* state{nullptr};
    uint32_t* revision{nullptr};
    std::vector<GlobalMenuAction>* pending_actions{nullptr};
};

DBusHandlerResult handle_menu_message(DBusConnection* conn, DBusMessage* msg, void* user_data) {
    auto* ctx = static_cast<HandlerCtx*>(user_data);

    // Re-register automatically if Obsidian Shell (AppMenu.Registrar) restarts
    if (dbus_message_is_signal(msg, "org.freedesktop.DBus", "NameOwnerChanged")) {
        const char* name = nullptr;
        const char* old_owner = nullptr;
        const char* new_owner = nullptr;
        if (dbus_message_get_args(msg, nullptr,
                                  DBUS_TYPE_STRING, &name,
                                  DBUS_TYPE_STRING, &old_owner,
                                  DBUS_TYPE_STRING, &new_owner,
                                  DBUS_TYPE_INVALID)) {
            if (name && std::strcmp(name, kRegistrarService) == 0 && new_owner && new_owner[0] != '\0') {
                register_with_registrar(conn);
            }
        }
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    const char* path = dbus_message_get_path(msg);
    if (!path || std::strcmp(path, kMenuPath) != 0) {
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    if (dbus_message_is_method_call(msg, "org.freedesktop.DBus.Introspectable", "Introspect")) {
        DBusMessage* reply = dbus_message_new_method_return(msg);
        if (reply) {
            dbus_message_append_args(reply, DBUS_TYPE_STRING, &kIntrospectXml, DBUS_TYPE_INVALID);
            dbus_connection_send(conn, reply, nullptr);
            dbus_message_unref(reply);
            dbus_connection_flush(conn);
        }
        return DBUS_HANDLER_RESULT_HANDLED;
    }

    if (dbus_message_is_method_call(msg, "org.freedesktop.DBus.Properties", "Get")) {
        const char* iface = nullptr;
        const char* prop = nullptr;
        if (dbus_message_get_args(msg, nullptr,
                                  DBUS_TYPE_STRING, &iface,
                                  DBUS_TYPE_STRING, &prop,
                                  DBUS_TYPE_INVALID) &&
            prop && std::strcmp(prop, "Version") == 0) {
            DBusMessage* reply = dbus_message_new_method_return(msg);
            if (reply) {
                DBusMessageIter it, var;
                uint32_t ver = 3;
                dbus_message_iter_init_append(reply, &it);
                dbus_message_iter_open_container(&it, DBUS_TYPE_VARIANT, "u", &var);
                dbus_message_iter_append_basic(&var, DBUS_TYPE_UINT32, &ver);
                dbus_message_iter_close_container(&it, &var);
                dbus_connection_send(conn, reply, nullptr);
                dbus_message_unref(reply);
                dbus_connection_flush(conn);
            }
            return DBUS_HANDLER_RESULT_HANDLED;
        }
    }

    if (dbus_message_is_method_call(msg, kMenuIface, "GetLayout")) {
        int32_t parent_id = 0;
        int32_t recursion_depth = -1;
        DBusMessageIter args;
        if (dbus_message_iter_init(msg, &args)) {
            if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_INT32) {
                dbus_message_iter_get_basic(&args, &parent_id);
            }
            if (dbus_message_iter_next(&args) && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_INT32) {
                dbus_message_iter_get_basic(&args, &recursion_depth);
            }
        }

        GlobalMenuState st;
        uint32_t rev = 1;
        {
            std::lock_guard<std::mutex> lk(*ctx->state_mu);
            st = *ctx->state;
            rev = *ctx->revision;
        }
        MenuNode root = build_menu_tree(st);
        const MenuNode* target = find_node(root, parent_id);
        if (!target) target = &root;

        DBusMessage* reply = dbus_message_new_method_return(msg);
        if (reply) {
            DBusMessageIter out;
            dbus_message_iter_init_append(reply, &out);
            dbus_message_iter_append_basic(&out, DBUS_TYPE_UINT32, &rev);
            append_menu_node(&out, *target, recursion_depth);
            dbus_connection_send(conn, reply, nullptr);
            dbus_message_unref(reply);
            dbus_connection_flush(conn);
        }
        return DBUS_HANDLER_RESULT_HANDLED;
    }

    if (dbus_message_is_method_call(msg, kMenuIface, "AboutToShow")) {
        DBusMessage* reply = dbus_message_new_method_return(msg);
        if (reply) {
            dbus_bool_t need_update = FALSE;
            dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &need_update, DBUS_TYPE_INVALID);
            dbus_connection_send(conn, reply, nullptr);
            dbus_message_unref(reply);
            dbus_connection_flush(conn);
        }
        return DBUS_HANDLER_RESULT_HANDLED;
    }

    if (dbus_message_is_method_call(msg, kMenuIface, "Event")) {
        int32_t item_id = 0;
        const char* ev_id = nullptr;
        DBusMessageIter args;
        if (dbus_message_iter_init(msg, &args)) {
            if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_INT32) {
                dbus_message_iter_get_basic(&args, &item_id);
            }
            if (dbus_message_iter_next(&args) && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING) {
                dbus_message_iter_get_basic(&args, &ev_id);
            }
        }
        if (ev_id && std::strcmp(ev_id, "clicked") == 0) {
            GlobalMenuState st;
            {
                std::lock_guard<std::mutex> lk(*ctx->state_mu);
                st = *ctx->state;
            }
            MenuNode root = build_menu_tree(st);
            if (const MenuNode* node = find_node(root, item_id)) {
                if (node->enabled && node->action != GlobalMenuAction::None) {
                    std::lock_guard<std::mutex> lk(*ctx->state_mu);
                    ctx->pending_actions->push_back(node->action);
                }
            }
        }
        if (!dbus_message_get_no_reply(msg)) {
            DBusMessage* reply = dbus_message_new_method_return(msg);
            if (reply) {
                dbus_connection_send(conn, reply, nullptr);
                dbus_message_unref(reply);
                dbus_connection_flush(conn);
            }
        }
        return DBUS_HANDLER_RESULT_HANDLED;
    }

    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

} // namespace

#endif // SYSMON_HAS_DBUS

GlobalMenuExporter::~GlobalMenuExporter() {
    stop();
}

void GlobalMenuExporter::start(const GlobalMenuState& initial_state) {
#ifdef SYSMON_HAS_DBUS
    if (running_.exchange(true, std::memory_order_acq_rel)) return;
    {
        std::lock_guard<std::mutex> lk(state_mu_);
        state_ = initial_state;
        revision_ = 1;
    }
    worker_ = std::thread([this]() { worker_loop(); });
#else
    (void)initial_state;
#endif
}

void GlobalMenuExporter::stop() {
    if (!running_.exchange(false, std::memory_order_acq_rel)) return;
    if (worker_.joinable()) {
        worker_.join();
    }
}

void GlobalMenuExporter::sync_state(const GlobalMenuState& state) {
#ifdef SYSMON_HAS_DBUS
    std::lock_guard<std::mutex> lk(state_mu_);
    if (state_ == state) return;
    state_ = state;
    ++revision_;
    layout_dirty_.store(true, std::memory_order_release);
#else
    (void)state;
#endif
}

std::vector<GlobalMenuAction> GlobalMenuExporter::take_pending_actions() {
    std::lock_guard<std::mutex> lk(state_mu_);
    std::vector<GlobalMenuAction> out;
    out.swap(pending_actions_);
    return out;
}

void GlobalMenuExporter::worker_loop() {
#ifdef SYSMON_HAS_DBUS
    DBusError err;
    dbus_error_init(&err);
    DBusConnection* conn = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
    if (dbus_error_is_set(&err) || !conn) {
        dbus_error_free(&err);
        return;
    }
    dbus_connection_set_exit_on_disconnect(conn, FALSE);

    HandlerCtx ctx{&state_mu_, &state_, &revision_, &pending_actions_};
    dbus_connection_add_filter(conn, handle_menu_message, &ctx, nullptr);

    dbus_bus_add_match(conn,
                       "type='signal',interface='org.freedesktop.DBus',member='NameOwnerChanged',"
                       "arg0='com.canonical.AppMenu.Registrar'",
                       &err);
    dbus_error_free(&err);

    register_with_registrar(conn);

    while (running_.load(std::memory_order_acquire)) {
        if (layout_dirty_.exchange(false, std::memory_order_acq_rel)) {
            uint32_t rev = 1;
            {
                std::lock_guard<std::mutex> lk(state_mu_);
                rev = revision_;
            }
            emit_layout_updated(conn, rev);
        }
        if (!dbus_connection_read_write_dispatch(conn, 100)) {
            break;
        }
    }

    unregister_from_registrar(conn);
    dbus_connection_remove_filter(conn, handle_menu_message, &ctx);
    dbus_connection_close(conn);
    dbus_connection_unref(conn);
#endif
}

} // namespace sysmon

