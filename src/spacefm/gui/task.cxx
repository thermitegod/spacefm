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

#include <format>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "gui/task-view.hxx"
#include "gui/task.hxx"

#include "gui/dialog/overwrite.hxx"

#include "vfs/task/manager.hxx"

gui::task::task(Gtk::ApplicationWindow& parent,
                const std::shared_ptr<vfs::task_manager>& task_manager,
                const std::shared_ptr<config::settings>& settings)
    : parent_(parent),
      task_manager_(task_manager),
      settings_(settings),
      view_(task_manager, settings)
{
    set_orientation(Gtk::Orientation::VERTICAL);
    set_size_request(-1, 300);

    scrolled_window_.set_has_frame(true);
    scrolled_window_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scrolled_window_.set_expand(true);
    scrolled_window_.set_child(view_);
    append(scrolled_window_);

    dispatcher_.connect(sigc::mem_fun(*this, &task::on_dispatch));

    const auto wake = [this](std::uint64_t) { dispatcher_.emit(); };
    manager_connections_.push_back(task_manager_->signal_task_added().connect(wake));
    manager_connections_.push_back(task_manager_->signal_task_finished().connect(wake));
    manager_connections_.push_back(task_manager_->signal_task_cancelled().connect(wake));
    manager_connections_.push_back(task_manager_->signal_task_stopped().connect(wake));
    manager_connections_.push_back(task_manager_->signal_task_removed().connect(wake));

    manager_connections_.push_back(task_manager_->signal_task_error().connect(
        [this](const vfs::task_error& error)
        {
            {
                std::scoped_lock lock(pending_mutex_);
                pending_errors_.push_back(error);
            }
            dispatcher_.emit();
        }));

    manager_connections_.push_back(task_manager_->signal_task_collision().connect(
        [this](const std::shared_ptr<vfs::task_collision>& collision)
        {
            {
                std::scoped_lock lock(pending_mutex_);
                pending_collisions_.push_back(collision);
            }
            dispatcher_.emit();
        }));

    update_visibility();
    update_timer();
}

gui::task::~task()
{
    for (auto& connection : manager_connections_)
    {
        connection.disconnect();
    }
    update_timer_.disconnect();
    visibility_timer_.disconnect();
}

void
gui::task::toggle_visible() noexcept
{
    visible_override_ = !get_visible();
    update_visibility();

    if (*visible_override_)
    {
        view_.refresh();
    }
}

void
gui::task::on_dispatch() noexcept
{
    startup_ = false;

    std::vector<vfs::task_error> errors;
    std::vector<std::shared_ptr<vfs::task_collision>> collisions;
    {
        std::scoped_lock lock(pending_mutex_);
        errors.swap(pending_errors_);
        collisions.swap(pending_collisions_);
    }

    view_.refresh();
    update_visibility();
    update_timer();

    for (const auto& error : errors)
    {
        auto alert = Gtk::AlertDialog::create("Task Error");
        alert->set_detail(std::format("Task ID: {}\n{}", error.task_id, error.message));
        alert->set_modal(true);
        alert->show(parent_);
    }

    for (const auto& collision : collisions)
    {
        Gtk::make_managed<gui::dialog::overwrite>(parent_, collision);
    }
}

void
gui::task::update_visibility() noexcept
{
    if (visible_override_)
    {
        set_visible(*visible_override_);
        return;
    }

    if (task_manager_->empty())
    {
        delay_elapsed_ = false;
        visibility_timer_.disconnect();
    }
    else if (!delay_elapsed_ && !visibility_timer_.connected())
    {
        visibility_timer_ = Glib::signal_timeout().connect(
            [this]
            {
                delay_elapsed_ = true;
                update_visibility();
                return false;
            },
            static_cast<std::uint32_t>(std::chrono::milliseconds{500}.count()));
    }

    set_visible(settings_->tasks.keep_visible || delay_elapsed_ ||
                (startup_ && settings_->tasks.show_on_start));
}

void
gui::task::update_timer() noexcept
{
    if (task_manager_->empty() || update_timer_.connected())
    {
        return;
    }

    update_timer_ = Glib::signal_timeout().connect(
        [this]
        {
            view_.refresh();
            update_visibility();
            return !task_manager_->empty();
        },
        static_cast<std::uint32_t>(std::chrono::milliseconds{500}.count()));
}
