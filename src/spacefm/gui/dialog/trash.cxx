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

#include <algorithm>
#include <chrono>
#include <compare>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <cstdint>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "gui/dialog/trash.hxx"
#include "gui/dialog/widgets/button-box.hxx"

#include "vfs/task/manager.hxx"
#include "vfs/trash-can.hxx"

// TODO
// use inotify to update file view

gui::dialog::trash::trash(Gtk::ApplicationWindow& parent,
                          const std::shared_ptr<vfs::task_manager>& task_manager,
                          const std::shared_ptr<config::settings>& settings)
    : settings_(settings),
      task_manager_(task_manager)
{
    set_transient_for(parent);
    set_modal(false);
    set_title("Trash Manager");
    set_default_size(1000, 700);

    box_.set_margin(5);
    set_child(box_);

    // trash cans //
    create_can_model();
    can_selection_ = Gtk::SingleSelection::create(can_store_);
    can_selection_->set_autoselect(true);
    can_selection_->set_can_unselect(false);
    can_view_.set_model(can_selection_);

    auto can_factory = Gtk::SignalListItemFactory::create();
    can_factory->signal_setup().connect(
        sigc::bind(sigc::mem_fun(*this, &trash::on_setup_label), Gtk::Align::START));
    can_factory->signal_bind().connect(sigc::mem_fun(*this, &trash::on_bind_can));
    can_view_.set_factory(can_factory);

    can_scrolled_.set_has_frame(true);
    can_scrolled_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    can_scrolled_.set_child(can_view_);

    // trashed files //
    create_files_model();
    files_selection_ = Gtk::SingleSelection::create(files_store_);
    files_selection_->set_autoselect(false);
    files_selection_->set_can_unselect(true);
    files_view_.set_model(files_selection_);
    files_view_.set_reorderable(false);
    files_view_.add_css_class("data-table");
    add_columns();
    create_context_menu();

    files_scrolled_.set_has_frame(true);
    files_scrolled_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    files_scrolled_.set_expand(true);
    files_scrolled_.set_child(files_view_);

    files_box_.append(files_scrolled_);
    files_box_.append(status_label_);

    // Layout //
    paned_.set_start_child(can_scrolled_);
    paned_.set_end_child(files_box_);
    paned_.set_resize_start_child(false);
    paned_.set_shrink_start_child(false);
    paned_.set_position(250);
    paned_.set_expand(true);
    box_.append(paned_);

    // keybindings
    auto key_controller = Gtk::EventControllerKey::create();
    key_controller->signal_key_pressed().connect(sigc::mem_fun(*this, &trash::on_key_press), false);
    add_controller(key_controller);

    // Buttons //
    auto* buttons = gui::widget::ButtonBox::create({
        {"Unselect All", [this] { on_button_unselect_all_clicked(); }, &button_unselect_all_},
        {"Select All", [this] { on_button_select_all_clicked(); }, &button_select_all_},
        {"Delete Selected", [this] { on_button_delete_clicked(); }, &button_delete_},
        {"Restore Selected", [this] { on_button_restore_clicked(); }, &button_restore_},
        {"Update", [this] { on_button_update_clicked(); }, &button_update_},
        {"Close", [this] { on_button_close_clicked(); }, &button_close_},
    });
    box_.append(*buttons);

    can_selection_->signal_selection_changed().connect(
        sigc::mem_fun(*this, &trash::on_can_selected));

    populate_files();

    set_visible(true);
    button_close_->grab_focus();
}

gui::dialog::trash::~trash()
{
    for (auto& [list_item, connection] : check_connections_)
    {
        connection.disconnect();
    }
    context_menu_.unparent();
}

bool
gui::dialog::trash::on_key_press(std::uint32_t keyval, std::uint32_t keycode,
                                 Gdk::ModifierType state) noexcept
{
    (void)keycode;
    (void)state;
    if (keyval == GDK_KEY_Escape)
    {
        on_button_close_clicked();
        return true;
    }
    return false;
}

void
gui::dialog::trash::create_can_model() noexcept
{
    can_store_ = Gio::ListStore<CanColumns>::create();
    for (const auto& can : vfs::trash_can::all())
    {
        can_store_->append(CanColumns::create(can));
    }
}

void
gui::dialog::trash::create_files_model() noexcept
{
    files_store_ = Gio::ListStore<ItemColumns>::create();
}

void
gui::dialog::trash::populate_files() noexcept
{
    // button_close_->grab_focus();

    files_store_->remove_all();
    checked_count_ = 0;
    current_can_ = std::nullopt;

    const auto selected =
        std::dynamic_pointer_cast<CanColumns>(can_selection_->get_selected_item());
    if (selected)
    {
        current_can_ = selected->can_;
        for (const auto& item : current_can_->items())
        {
            files_store_->append(ItemColumns::create(
                item,
                std::format("{:%Y-%m-%d %H:%M:%S}",
                            std::chrono::floor<std::chrono::seconds>(item.time))));
        }
    }

    update_ui();
}

void
gui::dialog::trash::update_ui() noexcept
{
    const auto total = files_store_->get_n_items();
    const bool any_checked = checked_count_ > 0;

    button_delete_->set_sensitive(any_checked);
    button_restore_->set_sensitive(any_checked);
    button_unselect_all_->set_sensitive(any_checked);
    button_select_all_->set_sensitive(checked_count_ < total);
    button_update_->set_sensitive(current_can_ != std::nullopt);

    if (!current_can_)
    {
        status_label_.set_text("No trash cans found");
        return;
    }
    status_label_.set_text(std::format("{} of {} item(s) selected", checked_count_, total));
}

std::vector<Glib::RefPtr<gui::dialog::trash::ItemColumns>>
gui::dialog::trash::checked_items() const noexcept
{
    std::vector<Glib::RefPtr<ItemColumns>> checked;
    for (const auto i : std::views::iota(0u, files_store_->get_n_items()))
    {
        auto item = files_store_->get_item(i);
        if (item && item->checked())
        {
            checked.push_back(std::move(item));
        }
    }
    return checked;
}

std::vector<Glib::RefPtr<gui::dialog::trash::ItemColumns>>
gui::dialog::trash::context_targets() const noexcept
{
    const auto item = selected_item();
    if (!item)
    {
        return {};
    }

    if (item->checked())
    {
        return checked_items();
    }
    return {item};
}

Glib::RefPtr<gui::dialog::trash::ItemColumns>
gui::dialog::trash::selected_item() const noexcept
{
    return std::dynamic_pointer_cast<ItemColumns>(files_selection_->get_selected_item());
}

void
gui::dialog::trash::remove_rows(const std::vector<Glib::RefPtr<ItemColumns>>& items) noexcept
{
    button_close_->grab_focus();

    for (const auto& item : items)
    {
        if (const auto [found, position] = files_store_->find(item); found)
        {
            files_store_->remove(position);
            if (item->checked() && checked_count_ > 0)
            {
                checked_count_ -= 1;
            }
        }
    }
    update_ui();
}

void
gui::dialog::trash::delete_items(const std::vector<Glib::RefPtr<ItemColumns>>& items) noexcept
{
    if (!current_can_)
    {
        return;
    }

    std::vector<std::filesystem::path> paths;
    paths.reserve(items.size() * 2);
    for (const auto& item : items)
    {
        paths.push_back(item->item_.trash_path);
        paths.push_back(item->item_.info_path);
    }

    auto task = vfs::remove_task{
        .paths = paths,
    };
    task_manager_->add(task);

    remove_rows(items);
}

void
gui::dialog::trash::restore_items(const std::vector<Glib::RefPtr<ItemColumns>>& items) noexcept
{
    if (!current_can_)
    {
        return;
    }

    std::vector<std::filesystem::path> paths;
    paths.reserve(items.size());
    for (const auto& item : items)
    {
        paths.push_back(item->item_.info_path);
    }

    auto task = vfs::trash_restore_task{
        .paths = paths,
    };
    task_manager_->add(task);

    remove_rows(items);
}

void
gui::dialog::trash::confirm(std::string_view title, std::string_view detail,
                            std::copyable_function<void() const> on_confirm) noexcept
{
    auto dialog = Gtk::AlertDialog::create(std::string(title));
    dialog->set_detail(std::string(detail));
    dialog->set_modal(true);
    dialog->set_buttons({"Cancel", "Confirm"});
    dialog->set_cancel_button(0);
    dialog->set_default_button(0);

    auto slot = [dialog, on_confirm = std::move(on_confirm)](Glib::RefPtr<Gio::AsyncResult>& result)
    {
        try
        {
            if (dialog->choose_finish(result) == 1)
            { // Confirm Button
                on_confirm();
            }
        }
        catch (...)
        { // Closed
        }
    };
    dialog->choose(*this, slot);
}

void
gui::dialog::trash::request_restore(std::vector<Glib::RefPtr<ItemColumns>> items) noexcept
{
    if (items.empty())
    {
        return;
    }

    if (!settings_->dialog.trash.confirm_restore)
    {
        restore_items(items);
        return;
    }

    const auto title = std::format("Restore {} item(s)?", items.size());
    const auto detail =
        items.size() == 1
            ? std::format("'{}' will be restored to:\n{}",
                          items.front()->filename_,
                          items.front()->item_.original_path.string())
            : std::string("Selected items will be restored to their original locations.");

    confirm(title, detail, [this, items = std::move(items)] { restore_items(items); });
}

void
gui::dialog::trash::request_delete(std::vector<Glib::RefPtr<ItemColumns>> items) noexcept
{
    if (items.empty())
    {
        return;
    }

    if (!settings_->dialog.trash.confirm_delete)
    {
        delete_items(items);
        return;
    }

    const auto title = std::format("Permanently delete {} item(s)?", items.size());
    const auto detail =
        items.size() == 1
            ? std::format("'{}' will be permanently deleted. This cannot be undone.",
                          items.front()->filename_)
            : std::string("Selected items will be permanently deleted. This cannot be undone.");

    confirm(title, detail, [this, items = std::move(items)] { delete_items(items); });
}

void
gui::dialog::trash::on_can_selected(std::uint32_t position, std::uint32_t n_items) noexcept
{
    (void)position;
    (void)n_items;
    populate_files();
}

void
gui::dialog::trash::set_item_checked(const Glib::RefPtr<ItemColumns>& item,
                                     const bool checked) noexcept
{
    if (!item->set_checked(checked))
    {
        return;
    }

    if (checked)
    {
        checked_count_ += 1;
    }
    else
    {
        checked_count_ -= 1;
    }

    update_ui();
}

void
gui::dialog::trash::toggle_row(Gtk::ListItem* list_item) noexcept
{
    if (const auto col = std::dynamic_pointer_cast<ItemColumns>(list_item->get_item()))
    {
        set_item_checked(col, !col->checked());
    }
}

void
gui::dialog::trash::set_all_checked(const bool checked) noexcept
{
    const auto total = files_store_->get_n_items();
    for (const auto i : std::views::iota(0u, total))
    {
        if (const auto item = files_store_->get_item(i))
        {
            item->set_checked(checked);
        }
    }
    checked_count_ = checked ? total : 0;

    update_ui();
}

void
gui::dialog::trash::on_button_select_all_clicked() noexcept
{
    set_all_checked(true);
}

void
gui::dialog::trash::on_button_unselect_all_clicked() noexcept
{
    set_all_checked(false);
}

void
gui::dialog::trash::on_button_delete_clicked() noexcept
{
    request_delete(checked_items());
}

void
gui::dialog::trash::on_button_restore_clicked() noexcept
{
    request_restore(checked_items());
}

void
gui::dialog::trash::on_button_update_clicked() noexcept
{
    populate_files();
}

void
gui::dialog::trash::on_button_close_clicked() noexcept
{
    close();
}

void
gui::dialog::trash::create_context_menu() noexcept
{
    actions_ = Gio::SimpleActionGroup::create();
    actions_->add_action("delete", sigc::mem_fun(*this, &trash::on_menu_delete));
    actions_->add_action("restore", sigc::mem_fun(*this, &trash::on_menu_restore));
    insert_action_group("trash", actions_);

    auto menu = Gio::Menu::create();
    menu->append("Delete", "trash.delete");
    menu->append("Restore", "trash.restore");

    context_menu_.set_menu_model(menu);
    context_menu_.set_parent(files_view_);
    context_menu_.set_has_arrow(false);
    context_menu_.set_halign(Gtk::Align::START);

    auto click = Gtk::GestureClick::create();
    click->set_button(GDK_BUTTON_SECONDARY);
    click->signal_pressed().connect(sigc::mem_fun(*this, &trash::on_context_click));
    files_view_.add_controller(click);
}

void
gui::dialog::trash::attach_row_gestures(Gtk::Widget& child, Gtk::ListItem* list_item) noexcept
{
    Gtk::Widget* cell = child.get_parent();
    if (!cell)
    {
        cell = &child;
    }

    auto toggle = Gtk::GestureClick::create();
    toggle->set_button(GDK_BUTTON_PRIMARY);
    toggle->signal_released().connect(
        [this, list_item](const std::int32_t n_press, double, double)
        {
            if (n_press == 1)
            {
                toggle_row(list_item);
            }
        });
    cell->add_controller(toggle);

    auto context = Gtk::GestureClick::create();
    context->set_button(GDK_BUTTON_SECONDARY);
    context->signal_pressed().connect([this, list_item](std::int32_t, double, double)
                                      { context_row_ = list_item->get_position(); });
    cell->add_controller(context);
}

void
gui::dialog::trash::on_context_click(std::int32_t n_press, double x, double y) noexcept
{
    (void)n_press;

    if (!context_row_)
    {
        return;
    }
    files_selection_->set_selected(*std::exchange(context_row_, std::nullopt));

    context_menu_.set_pointing_to(
        Gdk::Rectangle(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), 1, 1));
    context_menu_.popup();
}

void
gui::dialog::trash::on_menu_delete() noexcept
{
    request_delete(context_targets());
}

void
gui::dialog::trash::on_menu_restore() noexcept
{
    request_restore(context_targets());
}

void
gui::dialog::trash::add_columns() noexcept
{
    { // batch checkbox
        auto factory = Gtk::SignalListItemFactory::create();
        factory->signal_setup().connect(sigc::mem_fun(*this, &trash::on_setup_check));
        factory->signal_bind().connect(sigc::mem_fun(*this, &trash::on_bind_check));
        factory->signal_unbind().connect(sigc::mem_fun(*this, &trash::on_unbind_check));
        factory->signal_teardown().connect(sigc::mem_fun(*this, &trash::on_unbind_check));
        auto column = Gtk::ColumnViewColumn::create("", factory);
        column->set_fixed_width(40);
        files_view_.append_column(column);
    }

    { // filename
        auto factory = Gtk::SignalListItemFactory::create();
        factory->signal_setup().connect(
            sigc::bind(sigc::mem_fun(*this, &trash::on_setup_file_label), Gtk::Align::START));
        factory->signal_bind().connect(sigc::mem_fun(*this, &trash::on_bind_name));
        auto column = Gtk::ColumnViewColumn::create("Name", factory);
        column->set_expand(true);
        files_view_.append_column(column);
    }

    { // date
        auto factory = Gtk::SignalListItemFactory::create();
        factory->signal_setup().connect(
            sigc::bind(sigc::mem_fun(*this, &trash::on_setup_file_label), Gtk::Align::START));
        factory->signal_bind().connect(sigc::mem_fun(*this, &trash::on_bind_date));
        auto column = Gtk::ColumnViewColumn::create("Date Trashed", factory);
        files_view_.append_column(column);
    }
}

void
gui::dialog::trash::on_setup_label(const Glib::RefPtr<Gtk::ListItem>& item,
                                   Gtk::Align halign) noexcept
{
    item->set_child(*Gtk::make_managed<Gtk::Label>("", halign));
}

void
gui::dialog::trash::on_bind_can(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    const auto col = std::dynamic_pointer_cast<CanColumns>(item->get_item());
    auto* label = dynamic_cast<Gtk::Label*>(item->get_child());
    if (!col || !label)
    {
        return;
    }
    label->set_text(col->label_);
    label->set_tooltip_text(col->can_.trash_path().string());
}

void
gui::dialog::trash::on_setup_file_label(const Glib::RefPtr<Gtk::ListItem>& item,
                                        Gtk::Align halign) noexcept
{
    auto* label = Gtk::make_managed<Gtk::Label>("", halign);
    label->set_ellipsize(Pango::EllipsizeMode::END);
    item->set_child(*label);
    attach_row_gestures(*label, item.get());
}

void
gui::dialog::trash::on_bind_name(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    const auto col = std::dynamic_pointer_cast<ItemColumns>(item->get_item());
    auto* label = dynamic_cast<Gtk::Label*>(item->get_child());
    if (!col || !label)
    {
        return;
    }
    label->set_text(col->filename_);
    label->set_tooltip_text(col->item_.original_path.string());
}

void
gui::dialog::trash::on_bind_date(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    const auto col = std::dynamic_pointer_cast<ItemColumns>(item->get_item());
    auto* label = dynamic_cast<Gtk::Label*>(item->get_child());
    if (!col || !label)
    {
        return;
    }
    label->set_text(col->date_);
}

void
gui::dialog::trash::on_setup_check(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    auto* check = Gtk::make_managed<Gtk::CheckButton>();
    check->set_halign(Gtk::Align::CENTER);

    check->signal_toggled().connect(
        [this, check, list_item = item.get()]
        {
            if (const auto col = std::dynamic_pointer_cast<ItemColumns>(list_item->get_item()))
            {
                set_item_checked(col, check->get_active());
            }
        });

    item->set_child(*check);
    attach_row_gestures(*check, item.get());
}

void
gui::dialog::trash::on_bind_check(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    const auto col = std::dynamic_pointer_cast<ItemColumns>(item->get_item());
    auto* check = dynamic_cast<Gtk::CheckButton*>(item->get_child());
    if (!col || !check)
    {
        return;
    }
    check->set_active(col->checked());

    auto& connection = check_connections_[item.get()];
    connection.disconnect();
    connection =
        col->signal_checked().connect(sigc::mem_fun(*check, &Gtk::CheckButton::set_active));
}

void
gui::dialog::trash::on_unbind_check(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    if (const auto it = check_connections_.find(item.get()); it != check_connections_.end())
    {
        it->second.disconnect();
        check_connections_.erase(it);
    }
}
