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

#include <filesystem>
#include <memory>
#include <span>

#include <cstdint>

#include <gtkmm.h>

#include "settings/settings.hxx"

#include "gui/layout.hxx"
#include "gui/menubar.hxx"
#include "gui/task.hxx"

#include "vfs/bookmarks.hxx"
#include "vfs/task/manager.hxx"
#include "vfs/volume/manager.hxx"

namespace gui
{
class main_window : public Gtk::ApplicationWindow
{
  public:
    main_window(const Glib::RefPtr<Gtk::Application>& app, const std::uint64_t window_id,
                const std::shared_ptr<vfs::task_manager>& task_manager,
                const std::shared_ptr<vfs::volume_manager>& volume_manager,
                const std::shared_ptr<config::settings>& settings);
    ~main_window();

    void open_files(config::panel_id panel, std::span<const std::filesystem::path> paths) noexcept;
    // void new_window(std::span<const std::filesystem::path> paths) noexcept;
    void new_window() noexcept;

  private:
    std::uint64_t window_id_;
    std::shared_ptr<vfs::task_manager> task_manager_;
    std::shared_ptr<vfs::volume_manager> volume_manager_;
    std::shared_ptr<config::settings> settings_;
    std::shared_ptr<vfs::bookmarks> bookmark_manager_ = std::make_shared<vfs::bookmarks>();

    Gtk::Box box_;
    gui::menubar menubar_;
    Gtk::Paned pane_;

    gui::layout layout_ = gui::layout(*this, window_id_, volume_manager_, task_manager_, settings_);

    gui::task tasks_ = gui::task(*this, task_manager_, settings_);

    bool keep_state_ = false;

    void add_shortcuts() noexcept;

    void setup_task_pane() noexcept;
    void toggle_task_pane() noexcept;

    void on_open() noexcept;
    void on_open_search() noexcept;
    void on_open_terminal() noexcept;
    void on_open_new_window() noexcept;
    void on_restore_window() noexcept;
    void on_close() noexcept;
    void on_quit() noexcept;
    void on_set_title() noexcept;
    void on_fullscreen() noexcept;
    void on_open_trash_manager() noexcept;
    void on_open_task_manager() noexcept;
    void on_open_keybindings() noexcept;
    void on_open_preferences() noexcept;
    void on_bookmark_add() noexcept;
    void on_open_bookmark_manager() noexcept;
    void on_open_about() noexcept;
    void on_open_donate() noexcept;

    void on_new_tab() noexcept;
    void on_new_tab_here() noexcept;
    void on_close_tab() noexcept;

    void on_update_window_title() noexcept;
};
} // namespace gui
