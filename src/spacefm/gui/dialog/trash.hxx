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
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <cstdint>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "vfs/task/manager.hxx"
#include "vfs/trash-can.hxx"

namespace gui::dialog
{
class trash : public Gtk::ApplicationWindow
{
  public:
    explicit trash(Gtk::ApplicationWindow& parent,
                   const std::shared_ptr<vfs::task_manager>& task_manager,
                   const std::shared_ptr<config::settings>& settings);
    ~trash() override;

  private:
    std::shared_ptr<config::settings> settings_;
    std::shared_ptr<vfs::task_manager> task_manager_;

    std::optional<vfs::trash_can> current_can_{std::nullopt};

    class CanColumns : public Glib::Object
    {
      public:
        vfs::trash_can can_;
        std::string label_;

        static Glib::RefPtr<CanColumns>
        create(const vfs::trash_can& can)
        {
            return Glib::make_refptr_for_instance<CanColumns>(new CanColumns(can));
        }

      protected:
        explicit CanColumns(const vfs::trash_can& can)
            : Glib::ObjectBase(typeid(CanColumns)),
              can_(can),
              label_(can.is_home() ? "Home Trash" : can.topdir().string())
        {
        }
    };

    class ItemColumns : public Glib::Object
    {
      public:
        std::string filename_;
        std::string date_;

        vfs::trash_item item_;

        [[nodiscard]] bool
        checked() const noexcept
        {
            return checked_;
        }

        bool
        set_checked(const bool checked) noexcept
        {
            if (checked_ == checked)
            {
                return false;
            }
            checked_ = checked;
            signal_checked_.emit(checked);
            return true;
        }

        [[nodiscard]] sigc::signal<void(bool)>&
        signal_checked() noexcept
        {
            return signal_checked_;
        }

        static Glib::RefPtr<ItemColumns>
        create(const vfs::trash_item& item, std::string_view date)
        {
            return Glib::make_refptr_for_instance<ItemColumns>(new ItemColumns(item, date));
        }

      protected:
        ItemColumns(const vfs::trash_item& item, std::string_view date)
            : Glib::ObjectBase(typeid(ItemColumns)),
              filename_(item.original_filename.string()),
              date_(date),
              item_(item)
        {
        }

      private:
        bool checked_ = false;
        sigc::signal<void(bool)> signal_checked_;
    };

    Gtk::Box box_{Gtk::Orientation::VERTICAL, 5};
    Gtk::Paned paned_{Gtk::Orientation::HORIZONTAL};

    Gtk::ScrolledWindow can_scrolled_;
    Gtk::ListView can_view_;
    Glib::RefPtr<Gio::ListStore<CanColumns>> can_store_;
    Glib::RefPtr<Gtk::SingleSelection> can_selection_;

    Gtk::Box files_box_{Gtk::Orientation::VERTICAL, 5};
    Gtk::ScrolledWindow files_scrolled_;
    Gtk::ColumnView files_view_;
    Glib::RefPtr<Gio::ListStore<ItemColumns>> files_store_;
    Glib::RefPtr<Gtk::SingleSelection> files_selection_;
    Gtk::Label status_label_;
    std::size_t checked_count_ = 0;

    Gtk::PopoverMenu context_menu_;
    Glib::RefPtr<Gio::SimpleActionGroup> actions_;
    std::optional<std::uint32_t> context_row_;

    std::unordered_map<Gtk::ListItem*, sigc::connection> check_connections_;

    Gtk::Button* button_select_all_ = nullptr;
    Gtk::Button* button_unselect_all_ = nullptr;
    Gtk::Button* button_delete_ = nullptr;
    Gtk::Button* button_restore_ = nullptr;
    Gtk::Button* button_update_ = nullptr;
    Gtk::Button* button_close_ = nullptr;

    void create_can_model() noexcept;
    void create_files_model() noexcept;
    void add_columns() noexcept;
    void create_context_menu() noexcept;
    void populate_files() noexcept;
    void update_ui() noexcept;
    void remove_rows(const std::vector<Glib::RefPtr<ItemColumns>>& items) noexcept;
    void delete_items(const std::vector<Glib::RefPtr<ItemColumns>>& items) noexcept;
    void restore_items(const std::vector<Glib::RefPtr<ItemColumns>>& items) noexcept;
    void request_delete(std::vector<Glib::RefPtr<ItemColumns>> items) noexcept;
    void request_restore(std::vector<Glib::RefPtr<ItemColumns>> items) noexcept;
    void confirm(std::string_view title, std::string_view detail,
                 std::copyable_function<void() const> on_confirm) noexcept;
    void attach_row_gestures(Gtk::Widget& child, Gtk::ListItem* list_item) noexcept;

    void set_item_checked(const Glib::RefPtr<ItemColumns>& item, bool checked) noexcept;
    void toggle_row(Gtk::ListItem* list_item) noexcept;

    [[nodiscard]] std::vector<Glib::RefPtr<ItemColumns>> checked_items() const noexcept;
    [[nodiscard]] std::vector<Glib::RefPtr<ItemColumns>> context_targets() const noexcept;
    [[nodiscard]] Glib::RefPtr<ItemColumns> selected_item() const noexcept;

    bool on_key_press(std::uint32_t keyval, std::uint32_t keycode,
                      Gdk::ModifierType state) noexcept;
    void on_can_selected(std::uint32_t position, std::uint32_t n_items) noexcept;

    void set_all_checked(bool checked) noexcept;
    void on_button_select_all_clicked() noexcept;
    void on_button_unselect_all_clicked() noexcept;
    void on_button_delete_clicked() noexcept;
    void on_button_restore_clicked() noexcept;
    void on_button_update_clicked() noexcept;
    void on_button_close_clicked() noexcept;

    void on_context_click(std::int32_t n_press, double x, double y) noexcept;
    void on_menu_delete() noexcept;
    void on_menu_restore() noexcept;

    void on_setup_label(const Glib::RefPtr<Gtk::ListItem>& item, Gtk::Align halign) noexcept;
    void on_bind_can(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_setup_file_label(const Glib::RefPtr<Gtk::ListItem>& item, Gtk::Align halign) noexcept;
    void on_bind_name(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_date(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_setup_check(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_check(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_unbind_check(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
};
} // namespace gui::dialog
