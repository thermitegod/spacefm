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

#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "gui/task-view.hxx"

#include "vfs/task/manager.hxx"

namespace gui
{
class task : public Gtk::Box
{
  public:
    task(Gtk::ApplicationWindow& parent, const std::shared_ptr<vfs::task_manager>& task_manager,
         const std::shared_ptr<config::settings>& settings);
    ~task() override;

    void toggle_visible() noexcept;

  private:
    void on_dispatch() noexcept;

    void update_visibility() noexcept;
    void update_timer() noexcept;

    Gtk::ApplicationWindow& parent_;
    std::shared_ptr<vfs::task_manager> task_manager_;
    std::shared_ptr<config::settings> settings_;
    std::optional<bool> visible_override_;
    bool startup_ = true;
    bool delay_elapsed_ = false;

    Gtk::ScrolledWindow scrolled_window_;
    gui::task_view view_;

    Glib::Dispatcher dispatcher_;
    std::mutex pending_mutex_;
    std::vector<vfs::task_error> pending_errors_;
    std::vector<std::shared_ptr<vfs::task_collision>> pending_collisions_;

    std::vector<sigc::connection> manager_connections_;
    sigc::connection update_timer_;
    sigc::connection visibility_timer_;
};
} // namespace gui
