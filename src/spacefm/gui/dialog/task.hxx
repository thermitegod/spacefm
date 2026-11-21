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

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "gui/task-view.hxx"

#include "vfs/task/manager.hxx"

namespace gui::dialog
{
class task : public Gtk::ApplicationWindow
{
  public:
    task(Gtk::ApplicationWindow& parent, const std::shared_ptr<vfs::task_manager>& task_manager,
         const std::shared_ptr<config::settings>& settings);
    ~task() override;

  private:
    std::shared_ptr<config::settings> settings_;
    std::shared_ptr<vfs::task_manager> task_manager_;

    Gtk::Box box_;
    Gtk::ScrolledWindow scrolled_window_;
    gui::task_view view_;

    Gtk::Label current_label_;
    Gtk::ProgressBar progress_bar_;

    Gtk::Button* button_pause_ = nullptr;
    Gtk::Button* button_resume_ = nullptr;
    Gtk::Button* button_cancel_ = nullptr;
    Gtk::Button* button_remove_ = nullptr;
    Gtk::Button* button_pause_all_ = nullptr;
    Gtk::Button* button_resume_all_ = nullptr;
    Gtk::Button* button_cancel_all_ = nullptr;
    Gtk::Button* button_close_ = nullptr;

    bool any_tasks_ = false;
    sigc::connection timer_;

    void on_refreshed(const vfs::task_manager_snapshot& snapshot);
    void on_selection_changed();
    void on_pause_clicked();
    void on_resume_clicked();
    void on_cancel_clicked();
    void on_remove_clicked();
    void update_buttons();

    bool on_key_press(std::uint32_t keyval, std::uint32_t keycode, Gdk::ModifierType state);
};
} // namespace gui::dialog
