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

#include <cstdint>

#include <gdkmm.h>
#include <gtkmm.h>

#include "settings/settings.hxx"

#include "gui/task-view.hxx"

#include "gui/dialog/task.hxx"
#include "gui/dialog/widgets/button-box.hxx"

#include "vfs/task/manager.hxx"

gui::dialog::task::task(Gtk::ApplicationWindow& parent,
                        const std::shared_ptr<vfs::task_manager>& task_manager,
                        const std::shared_ptr<config::settings>& settings)
    : settings_(settings),
      task_manager_(task_manager),
      view_(task_manager, settings)
{
    set_transient_for(parent);
    set_modal(false);

    set_default_size(600, 600);
    set_title("Task Manager");
    set_resizable(true);

    // Content //

    box_.set_orientation(Gtk::Orientation::VERTICAL);
    box_.set_spacing(5);
    box_.set_margin(5);

    scrolled_window_.set_has_frame(true);
    scrolled_window_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scrolled_window_.set_expand(true);
    scrolled_window_.set_child(view_);
    box_.append(scrolled_window_);

    current_label_.set_text("No tasks");
    current_label_.set_halign(Gtk::Align::START);
    box_.append(current_label_);

    progress_bar_.set_show_text(true);
    box_.append(progress_bar_);

    auto key_controller = Gtk::EventControllerKey::create();
    key_controller->signal_key_pressed().connect(sigc::mem_fun(*this, &task::on_key_press), false);
    add_controller(key_controller);

    // Buttons //
    auto* buttons = gui::widget::ButtonBox::create({
        {"Pause", [this] { on_pause_clicked(); }, &button_pause_},
        {"Resume", [this] { on_resume_clicked(); }, &button_resume_},
        {"Cancel Task", [this] { on_cancel_clicked(); }, &button_cancel_},
        {"Remove", [this] { on_remove_clicked(); }, &button_remove_},
        {"Pause All",
         [this]
         {
             task_manager_->pause_all();
             view_.refresh();
         },
         &button_pause_all_},
        {"Resume All",
         [this]
         {
             task_manager_->resume_all();
             view_.refresh();
         },
         &button_resume_all_},
        {"Cancel All",
         [this]
         {
             task_manager_->stop_all();
             view_.refresh();
         },
         &button_cancel_all_},
        {"Close", [this] { close(); }, &button_close_},
    });
    box_.append(*buttons);

    set_child(box_);

    view_.signal_refreshed().connect(sigc::mem_fun(*this, &task::on_refreshed));
    view_.signal_selection_changed().connect(sigc::mem_fun(*this, &task::on_selection_changed));

    timer_ = Glib::signal_timeout().connect(
        [this]
        {
            view_.refresh();
            return true;
        },
        static_cast<std::uint32_t>(std::chrono::milliseconds{500}.count()));

    signal_hide().connect([this] { timer_.disconnect(); });

    view_.refresh();

    set_visible(true);

    button_close_->grab_focus();
}

gui::dialog::task::~task()
{
    timer_.disconnect();
}

bool
gui::dialog::task::on_key_press(std::uint32_t keyval, std::uint32_t keycode,
                                Gdk::ModifierType state)
{
    (void)keycode;
    (void)state;
    if (keyval == GDK_KEY_Escape)
    {
        close();
        return true;
    }
    return false;
}

void
gui::dialog::task::on_pause_clicked()
{
    const auto id = view_.selected_task();
    if (id)
    {
        task_manager_->pause(*id);
        view_.refresh();
    }
}

void
gui::dialog::task::on_resume_clicked()
{
    const auto id = view_.selected_task();
    if (id)
    {
        task_manager_->resume(*id);
        view_.refresh();
    }
}

void
gui::dialog::task::on_cancel_clicked()
{
    const auto id = view_.selected_task();
    if (id)
    {
        task_manager_->stop(*id);
        view_.refresh();
    }
}

void
gui::dialog::task::on_remove_clicked()
{
    const auto id = view_.selected_task();
    if (id)
    {
        task_manager_->remove(*id);
        view_.refresh();
    }
}

void
gui::dialog::task::on_selection_changed()
{
    update_buttons();
}

void
gui::dialog::task::on_refreshed(const vfs::task_manager_snapshot& snapshot)
{
    any_tasks_ = snapshot.active.has_value() || !snapshot.queued.empty();

    if (snapshot.active)
    {
        const auto& active = *snapshot.active;
        current_label_.set_text(std::format("{} (task {}): {}",
                                            gui::task_view::kind_name(active.kind),
                                            active.id,
                                            gui::task_view::state_name(active.state)));

        if (active.progress.scanning)
        {
            progress_bar_.pulse();
            progress_bar_.set_text("Scanning...");
        }
        else
        {
            const auto value = gui::task_view::fraction(active.progress);
            progress_bar_.set_fraction(value);
            progress_bar_.set_text(std::format("{:.0f}%", value * 100.0));
        }
    }
    else
    {
        current_label_.set_text(snapshot.queued.empty() ? "No tasks" : "Waiting to start");
        progress_bar_.set_fraction(0.0);
        progress_bar_.set_text("");
    }

    update_buttons();
}

void
gui::dialog::task::update_buttons()
{
    const auto state = view_.selected_state();

    button_pause_->set_sensitive(
        state && (*state == vfs::task_state::pending || *state == vfs::task_state::running));
    button_resume_->set_sensitive(state && *state == vfs::task_state::paused);
    button_cancel_->set_sensitive(state.has_value());
    button_remove_->set_sensitive(state.has_value());

    button_pause_all_->set_sensitive(any_tasks_);
    button_resume_all_->set_sensitive(any_tasks_);
    button_cancel_all_->set_sensitive(any_tasks_);
}
