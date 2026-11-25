/**
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <chrono>
#include <deque>
#include <flat_map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <cstdint>

#include <sigc++/sigc++.h>

#include "vfs/user-dirs.hxx"

#include "logger.hxx"

namespace config
{
enum class panel_id : std::int32_t
{
    panel_1,
    panel_2,
    panel_3,
    panel_4,
};

enum class view_mode : std::int32_t
{
    grid,
    list,
    compact,
};

enum class sort_by : std::int32_t
{
    name,
    size,
    bytes,
    type,
    mime,
    perm,
    owner,
    group,
    atime,
    btime,
    ctime,
    mtime,
};

enum class sort_type : std::int32_t
{
    ascending,
    descending,
};

enum class sort_dir : std::int32_t
{
    first,
    mixed,
    last,
};

enum class sort_hidden : std::int32_t
{
    first,
    last,
};

enum class icon_size : std::int32_t
{
    xxx_small = 22,
    xx_small = 24,
    x_small = 32,
    small = 36,
    normal = 48,
    big = 64,
    x_big = 72,
    xx_big = 96,
    xxx_big = 128,
    large = 256,
    x_large = 512,
    xx_large = 1024,
};

struct sorting final
{
    bool show_hidden = true;
    bool sort_natural = true;
    bool sort_case = false;
    sort_by sort_by = sort_by::name;
    sort_dir sort_dir = sort_dir::first;
    sort_type sort_type = sort_type::ascending;
    sort_hidden sort_hidden = sort_hidden::first;
};

struct grid_state final
{
    icon_size icon_size = icon_size::normal;
    bool thumbnails = true;
};

struct list_state final
{
    icon_size icon_size = icon_size::small;
    bool compact = false;
    // Visible Columns
    bool name = true;
    bool size = true;
    bool bytes = false;
    bool type = false;
    bool mime = false;
    bool perm = false;
    bool owner = false;
    bool group = false;
    bool atime = false;
    bool btime = false;
    bool ctime = false;
    bool mtime = true;
};

struct tab_state final
{
    std::filesystem::path path = vfs::user::home();
    sorting sorting{};
    view_mode view = view_mode::grid;
    std::optional<grid_state> grid = std::nullopt; // only used for view_mode::grid
    std::optional<list_state> list = std::nullopt; // only used for view_mode::list
};

struct panel_state final
{
    bool is_visible = true;
    std::int32_t active_tab = 0;
    std::vector<tab_state> tabs;
};

struct window_state final
{
    std::flat_map<panel_id, panel_state> panels = {
        {panel_id::panel_1,
         panel_state{
             .is_visible = true,
             .active_tab = 0,
             .tabs = {{
                 .path = vfs::user::home(),
             }},
         }},
        {panel_id::panel_2,
         panel_state{
             .is_visible = false,
             .active_tab = 0,
             .tabs = {{
                 .path = vfs::user::home(),
             }},
         }},
        {panel_id::panel_3,
         panel_state{
             .is_visible = false,
             .active_tab = 0,
             .tabs = {{
                 .path = vfs::user::home(),
             }},
         }},
        {panel_id::panel_4,
         panel_state{
             .is_visible = false,
             .active_tab = 0,
             .tabs = {{
                 .path = vfs::user::home(),
             }},
         }},
    };
};

struct settings;

struct settings_on_disk
{
    struct general final
    {
        bool click_executes{false};
        bool single_click_executes{false};
        bool single_click_activate{false};

        bool confirm{true};
        bool confirm_delete{true};
        bool confirm_trash{true};

        bool auto_open_mounted_volumes{true};

        bool load_saved_tabs{true};

        bool use_si_prefix{false};
    };
    general general;

    struct interface final
    {
        bool show_sidebar{true};
        std::int32_t sidebar_width{200};
        // bool sidebar_show_home{true}; // should always show
        bool sidebar_show_advanced{false};
        bool sidebar_show_desktop{true};
        bool sidebar_show_documents{true};
        bool sidebar_show_download{true};
        bool sidebar_show_music{true};
        bool sidebar_show_pictures{true};
        bool sidebar_show_videos{true};

        bool always_show_tabs{true};
        bool show_tab_close_button{false};
        bool new_tab_here{true};

        bool show_toolbar_home{true};
        bool show_toolbar_refresh{true};
        bool show_toolbar_search{true};

        std::string window_title{"%d"};
    };
    interface interface;

    struct behavior final
    {
        bool switch_to_new_tabs{true};
        bool switch_to_restored_tabs{true};
    };
    behavior behavior;

    struct tasks final
    {
        bool keep_visible = false;
        bool show_on_start = false;
    };
    tasks tasks;

    struct dialog final
    {
        struct create final
        {
            bool filename{false};
            bool parent{false};
            bool path{false};
            bool target{false};
            bool confirm{false};
        };
        create create;

        struct rename final
        {
            bool copy{true};
            bool copyt{false};
            bool filename{true};
            bool link{false};
            bool linkt{false};
            bool parent{false};
            bool path{true};
            bool target{false};
            bool type{false};
            bool confirm{true};
        };
        rename rename;

        struct properties final
        {
            bool hash_md5{true};
            bool hash_sha1{true};
            bool hash_sha256{true};
            bool hash_sha512{true};
            bool hash_sha_3_256{false};
            bool hash_sha_3_512{false};
            bool hash_blake2b_256{false};
            bool hash_blake2b_512{false};
            bool hash_whirlpool{false};
            bool hash_crc32{false};
        };
        properties properties;

        struct task final
        {
            struct columns final
            {
                bool kind = true;
                bool id = false;
                bool state = true;
                bool file = true;
                bool progress = true;
                bool percent = false;
                bool eta = true;
                bool items = true;
                bool size = true;
                bool done = false;
                bool total = false;
                bool elapsed = true;
                bool speed = false;
                bool finish = false;
            };
            columns columns;
        };
        task task;

        struct trash final
        {
            bool confirm_restore{true};
            bool confirm_delete{true};
        };
        trash trash;
    };
    dialog dialog;

    struct defaults
    {
        sorting sorting;
        view_mode view = view_mode::grid;
        grid_state grid;
        list_state list;
    };
    defaults defaults;

  private:
    friend settings;

    std::flat_map<std::uint64_t, std::optional<window_state>> windows;
};

// TODO use getters and setters for settings?
// TODO use Glib::Property to notify on a setting change?
struct settings final : public settings_on_disk
{
  public:
    [[nodiscard]] std::optional<std::uint64_t>
    create_window_state(std::optional<window_state> state = std::nullopt) noexcept
    {
        std::scoped_lock lock(state_mutex_);

        const auto window_id = next_window_id();

        logger::trace("creating window_id {}", window_id);

        auto [it, inserted] = windows.try_emplace(window_id, std::nullopt);
        if (!inserted && it->second.has_value())
        {
            logger::error("settings for window_id {} already exist", window_id);
            return std::nullopt;
        }

        if (state)
        {
            it->second = *state;
        }
        else
        {
            it->second = window_state{};
        }

        return window_id;
    }

    [[nodiscard]] bool
    remove_window_state(const std::uint64_t window_id) noexcept
    {
        std::scoped_lock lock(state_mutex_);

        logger::trace("removing window_id {}", window_id);

        const auto it = windows.find(window_id);
        if (it == windows.end() || !it->second.has_value())
        {
            logger::error("trying to remove invalid window_id {}", window_id);
            return false;
        }
        restore_window.push_back(*it->second);
        it->second = std::nullopt;
        return true;
    }

    [[nodiscard]] std::optional<std::uint64_t>
    restore_window_state() noexcept
    {
        if (restore_window.empty())
        {
            return false;
        }
        auto state = restore_window.back();
        restore_window.pop_back();
        return create_window_state(state);
    }

    [[nodiscard]] std::optional<window_state>
    get_window_state(const std::uint64_t window_id) const noexcept
    {
        std::scoped_lock lock(state_mutex_);

        const auto it = windows.find(window_id);
        if (it == windows.end() || !it->second.has_value())
        {
            logger::error("trying to get invalid window_id {}", window_id);
            return std::nullopt;
        }
        return it->second;
    }

    void
    set_window_state(const std::uint64_t window_id, const window_state& state) noexcept
    {
        std::scoped_lock lock(state_mutex_);

        windows[window_id] = state;
    }

    [[nodiscard]] std::optional<panel_state>
    get_panel_state(const std::uint64_t window_id, const config::panel_id panel_id) const noexcept
    {
        std::scoped_lock lock(state_mutex_);

        const auto window_it = windows.find(window_id);
        if (window_it == windows.end() || !window_it->second.has_value())
        {
            logger::error("trying to get invalid window_id {}", window_id);
            return std::nullopt;
        }

        const auto& panels = window_it->second->panels;
        const auto panel_it = panels.find(panel_id);
        if (panel_it == panels.end())
        {
            logger::error("trying to get invalid panel_id {} in window_id {}",
                          std::to_underlying(panel_id),
                          window_id);
            return std::nullopt;
        }
        return panel_it->second;
    }

    void
    set_panel_state(const std::uint64_t window_id, const config::panel_id panel_id,
                    const panel_state& state) noexcept
    {
        if (!is_valid_window_state(window_id))
        {
            return;
        }

        std::scoped_lock lock(state_mutex_);

        auto& window = windows[window_id];
        window->panels[panel_id] = state;
    }

    [[nodiscard]] auto
    get_windows() const noexcept
    {
        std::scoped_lock lock(state_mutex_);

        return windows;
    }

    void
    clear_windows() noexcept
    {
        std::scoped_lock lock(state_mutex_);

        windows.clear();
    }

    [[nodiscard]] bool
    is_valid_window_state(const std::uint64_t window_id) noexcept
    {
        return get_window_state(window_id) != std::nullopt;
    }

  private:
    [[nodiscard]] std::uint64_t
    next_window_id() const noexcept
    {
        std::uint64_t id = 0;
        while (true)
        {
            const auto it = windows.find(id);
            // if (it == windows.end() || !it->second.has_value())
            if (it == windows.end())
            {
                return id;
            }
            id += 1;
        }
    }

    mutable std::mutex state_mutex_;

    std::deque<window_state> restore_window;

  public:
    [[nodiscard]] auto
    signal_autosave_request() noexcept
    {
        return signal_autosave_request_;
    }

    [[nodiscard]] auto
    signal_autosave_cancel() noexcept
    {
        return signal_autosave_cancel_;
    }

  private:
    sigc::signal<void()> signal_autosave_request_;
    sigc::signal<void()> signal_autosave_cancel_;
};
} // namespace config
