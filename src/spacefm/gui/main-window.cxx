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

#include <filesystem>
#include <memory>
#include <span>
#include <utility>

#include <cassert>
#include <cstdint>

#include <glibmm.h>
#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "gui/browser.hxx"
#include "gui/layout.hxx"
#include "gui/main-window.hxx"

#include "gui/dialog/about.hxx"
#include "gui/dialog/bookmarks.hxx"
#include "gui/dialog/donate.hxx"
#include "gui/dialog/preferences.hxx"
#include "gui/dialog/task.hxx"
#include "gui/dialog/text.hxx"
#include "gui/dialog/trash.hxx"

#include "logger.hxx"

gui::main_window::main_window(const Glib::RefPtr<Gtk::Application>& app,
                              const std::uint64_t window_id,
                              const std::shared_ptr<vfs::task_manager>& task_manager,
                              const std::shared_ptr<vfs::volume_manager>& volume_manager,
                              const std::shared_ptr<config::settings>& settings)
    : window_id_(window_id),
      task_manager_(task_manager),
      volume_manager_(volume_manager),
      settings_(settings)
{
    logger::debug("gui::main_window::main_window({})", window_id_);

    set_application(app);
    assert(get_application() != nullptr);

    if (!settings->is_valid_window_state(window_id_))
    {
        logger::warn("need to create window state before creating window");
        window_id_ = *settings_->create_window_state();
    }
    const auto window_state = settings_->get_window_state(window_id_);

    bookmark_manager_->signal_load_error().connect(
        [this](std::string_view msg)
        {
            auto dialog = Gtk::AlertDialog::create("Bookmark Load Error");
            dialog->set_detail(msg.data());
            dialog->set_modal(true);
            dialog->show(*this);
        });
    bookmark_manager_->signal_save_error().connect(
        [this](std::string_view msg)
        {
            auto dialog = Gtk::AlertDialog::create("Bookmark Save Error");
            dialog->set_detail(msg.data());
            dialog->set_modal(true);
            dialog->show(*this);
        });
    bookmark_manager_->load();

    set_title(PACKAGE_NAME_FANCY);

    add_shortcuts();

    set_size_request(500, 500);
#if 0 // defined(DEV_MODE)
    // Avoids having the window get tiled and messing up the dev layout
    set_size_request(1000, 1000);
    set_resizable(false);
#endif

    box_.set_orientation(Gtk::Orientation::VERTICAL);
    box_.append(menubar_);
    box_.append(layout_);
    pane_.set_orientation(Gtk::Orientation::VERTICAL);
    pane_.set_start_child(box_);
    pane_.set_end_child(tasks_);
    setup_task_pane();

    set_child(pane_);

    add_action("open", [this]() { on_open(); });
    add_action("search", [this]() { on_open_search(); });
    add_action("close", [this]() { on_close(); });
    add_action("quit", [this]() { on_quit(); });
    add_action("terminal", [this]() { on_open_terminal(); });
    add_action("new_window", [this]() { on_open_new_window(); });
    add_action("restore_window", [this]() { on_restore_window(); });
    add_action("title", [this]() { on_set_title(); });
    add_action("fullscreen", [this]() { on_fullscreen(); });
    add_action("keybindings", [this]() { on_open_keybindings(); });
    add_action("preferences", [this]() { on_open_preferences(); });
    add_action("donate", [this]() { on_open_donate(); });
    add_action("about", [this]() { on_open_about(); });
    add_action("bookmark_add", [this]() { on_bookmark_add(); });
    add_action("bookmark_manager", [this]() { on_open_bookmark_manager(); });
    add_action("trash_manager", [this]() { on_open_trash_manager(); });
    add_action("task_manager", [this]() { on_open_task_manager(); });
    add_action("task_pane", [this]() { toggle_task_pane(); });

    const std::vector<std::pair<config::panel_id, Glib::ustring>> panel_map = {
        {config::panel_id::panel_1, "panel_1"},
        {config::panel_id::panel_2, "panel_2"},
        {config::panel_id::panel_3, "panel_3"},
        {config::panel_id::panel_4, "panel_4"}};
    for (const auto& [panel_id, name] : panel_map)
    {
        const auto is_visible = settings_->get_panel_state(window_id_, panel_id)->is_visible;

        add_action_bool(
            name,
            [this, app, panel_id, name]()
            {
                bool make_visible = false;
                const auto panel_state = settings_->get_panel_state(window_id_, panel_id);
                if (!panel_state->is_visible)
                { // create new panel
                    make_visible = true;
                }
                else
                { // removing existing panel
                    make_visible = false;
                }

                settings_->set_panel_state(window_id_,
                                           panel_id,
                                           {
                                               .is_visible = !panel_state->is_visible,
                                               .active_tab = panel_state->active_tab,
                                               .tabs = panel_state->tabs,
                                           });

                settings_->signal_autosave_request().emit();

                layout_.set_pane_visible(panel_id, make_visible);

                auto action = lookup_action(name);
                auto simple_action = std::dynamic_pointer_cast<Gio::SimpleAction>(action);
                if (simple_action)
                {
                    simple_action->set_state(Glib::Variant<bool>::create(make_visible));
                }
            },
            is_visible);
    }

    add_action("todo",
               [this]()
               {
                   auto alert = Gtk::AlertDialog::create("Not Implemented");
                   alert->set_detail("TODO");
                   alert->set_modal(true);
                   alert->show(*this);
               });

    // Load panels / tabs
    for (const auto [panel_id, panel_state] : window_state->panels)
    {
        if (panel_state.is_visible)
        {
            layout_.set_pane_visible(panel_id, true);
        }
    }

    signal_close_request().connect(
        [this, app]()
        {
            auto windows = app->get_windows();

            // remove a windows state when it is closed
            // but do not remove state if there is only one window
            // to save all windows state use quit
            if (windows.size() > 1 && !keep_state_)
            {
                auto _ = settings_->remove_window_state(window_id_);
            }
            return false;
        },
        false);

    set_visible(true);
}

gui::main_window::~main_window()
{
    logger::debug("gui::main_window::~main_window({})", window_id_);
}

void
gui::main_window::add_shortcuts() noexcept
{
    auto controller = Gtk::ShortcutController::create();

    { // Open Terminal
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_F4);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.terminal"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // New Window
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_n, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.new_window"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Toggle Panel 1
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_1, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.panel_1"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Toggle Panel 2
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_2, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.panel_2"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Toggle Panel 3
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_3, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.panel_3"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Toggle Panel 4
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_4, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.panel_4"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Add Bookmark
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_d, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.bookmark_add"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Bookmark Manager
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_O,
                                                  Gdk::ModifierType::CONTROL_MASK |
                                                      Gdk::ModifierType::SHIFT_MASK);
        auto action =
            Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                        { return activate_action("win.bookmark_manager"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Quit
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_q, Gdk::ModifierType::CONTROL_MASK);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.quit"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Preferences
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_F12);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.preferences"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // Fullscreen
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_F11);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.fullscreen"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    { // About
        auto trigger = Gtk::KeyvalTrigger::create(GDK_KEY_F1);
        auto action = Gtk::CallbackAction::create([this](Gtk::Widget&, const Glib::VariantBase&)
                                                  { return activate_action("win.about"); });
        auto shortcut = Gtk::Shortcut::create(trigger, action);
        controller->add_shortcut(shortcut);
    }

    add_controller(controller);
}

void
gui::main_window::setup_task_pane() noexcept
{
    pane_.set_resize_start_child(true);
    pane_.set_shrink_start_child(false);
    pane_.set_resize_end_child(false);
    pane_.set_shrink_end_child(false);
}

void
gui::main_window::toggle_task_pane() noexcept
{
    tasks_.toggle_visible();
}

void
gui::main_window::on_close() noexcept
{
    close();
}

void
gui::main_window::on_quit() noexcept
{
    // save all open windows on quit
    keep_state_ = true;

    auto app = get_application();
    if (app)
    {
        auto windows = app->get_windows();
        for (auto* window : windows)
        {
            window->close();
        }
    }
}

void
gui::main_window::on_open() noexcept
{
    auto alert = Gtk::AlertDialog::create("Not Implemented");
    alert->set_detail("gui::main_window::on_open()");
    alert->set_modal(true);
    alert->show(*this);
}

void
gui::main_window::on_open_search() noexcept
{
    auto alert = Gtk::AlertDialog::create("Not Implemented");
    alert->set_detail("gui::main_window::on_open_search()");
    alert->set_modal(true);
    alert->show(*this);
}

void
gui::main_window::on_open_terminal() noexcept
{
    auto alert = Gtk::AlertDialog::create("Not Implemented");
    alert->set_detail("gui::main_window::on_open_terminal()");
    alert->set_modal(true);
    alert->show(*this);
}

void
gui::main_window::on_open_new_window() noexcept
{
    const auto new_window_id = settings_->create_window_state();
    if (!new_window_id)
    {
        logger::error("Failed to create new window state");
        return;
    }

    auto* window = Gtk::make_managed<gui::main_window>(get_application(),
                                                       *new_window_id,
                                                       task_manager_,
                                                       volume_manager_,
                                                       settings_);
    window->present();
}

void
gui::main_window::new_window() noexcept
{
    gui::main_window::on_open_new_window();
}

void
gui::main_window::on_restore_window() noexcept
{
    const auto restored_window_id = settings_->restore_window_state();
    if (!restored_window_id)
    {
        return;
    }

    auto* window = Gtk::make_managed<gui::main_window>(get_application(),
                                                       *restored_window_id,
                                                       task_manager_,
                                                       volume_manager_,
                                                       settings_);
    window->present();
}

void
gui::main_window::open_files(config::panel_id panel,
                             std::span<const std::filesystem::path> paths) noexcept
{
    auto* browser = layout_.get_browser(panel);
    if (!browser)
    {
        // TODO open panel?
        return;
    }

    for (const auto& path : paths)
    {
        browser->new_tab(path, true);
    }
}

void
gui::main_window::on_set_title() noexcept
{
    auto* dialog = Gtk::make_managed<gui::dialog::text>(
        *this,
        "Set Window Title Format",
        "Set window title format:\n\nUse:\n\t%n\tcurrent directory name (eg bin)\n\t%d\tcurrent "
        "directory path (eg /usr/bin)\n\t%t\tcurrent tab number",
        settings_->interface.window_title,
        "%d");
    dialog->signal_confirm().connect(
        [this](const dialog::text_response& response)
        {
            settings_->interface.window_title = response.text;
            on_update_window_title();
        });
}

void
gui::main_window::on_fullscreen() noexcept
{
    if (is_fullscreen())
    {
        fullscreen();
    }
    else
    {
        unfullscreen();
    }
}

void
gui::main_window::on_open_trash_manager() noexcept
{
    Gtk::make_managed<gui::dialog::trash>(*this, task_manager_, settings_);
}

void
gui::main_window::on_open_task_manager() noexcept
{
    Gtk::make_managed<gui::dialog::task>(*this, task_manager_, settings_);
}

void
gui::main_window::on_open_keybindings() noexcept
{
    auto alert = Gtk::AlertDialog::create("Not Implemented");
    alert->set_detail("gui::main_window::on_open_keybindings()");
    alert->set_modal(true);
    alert->show(*this);
}

void
gui::main_window::on_open_preferences() noexcept
{
    Gtk::make_managed<gui::dialog::preferences>(*this, settings_);
}

void
gui::main_window::on_open_about() noexcept
{
    Gtk::make_managed<gui::dialog::about>(*this);
}

void
gui::main_window::on_open_donate() noexcept
{
    Gtk::make_managed<gui::dialog::donate>(*this);
}

void
gui::main_window::on_bookmark_add() noexcept
{
}

void
gui::main_window::on_open_bookmark_manager() noexcept
{
    auto* dialog = Gtk::make_managed<gui::dialog::bookmarks>(*this, bookmark_manager_, settings_);
    dialog->signal_confirm().connect(
        [this](const auto& path)
        {
            // TODO choose which panel to open path in, or move this
            // into gui::browser and open in that panel.
            auto* browser = layout_.get_browser(config::panel_id::panel_1);
            if (browser)
            {
                browser->new_tab(path, settings_->behavior.switch_to_new_tabs);
            }
        });
}

void
gui::main_window::on_update_window_title() noexcept
{
#if 0
    std::string title = settings_->interface.window_title;
    if (title.empty())
    {
        title = "%d";
    }

    if (title.contains("%n"))
    {
        title = ztd::replace(title, "%n", "TODO");
    }
    if (title.contains("%d"))
    {
        title = ztd::replace(title, "%d", "TODO");
    }

    set_title(title.data());
#else
    set_title(PACKAGE_NAME_FANCY);
#endif
}
