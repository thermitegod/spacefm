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
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <cstddef>
#include <cstdint>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "settings/settings.hxx"

#include "vfs/task/manager.hxx"

namespace gui
{
class task_view final : public Gtk::ColumnView
{
  public:
    task_view(const std::shared_ptr<vfs::task_manager>& task_manager,
              const std::shared_ptr<config::settings>& settings);
    ~task_view() override;

    task_view(const task_view&) = delete;
    task_view& operator=(const task_view&) = delete;
    task_view(task_view&&) = delete;
    task_view& operator=(task_view&&) = delete;

    void refresh();

    // re-read the column visibility from the settings
    void apply_column_settings();

    [[nodiscard]] std::optional<std::uint64_t> selected_task() const;
    [[nodiscard]] std::optional<vfs::task_state> selected_state() const;

    [[nodiscard]] static double fraction(const vfs::task_progress& progress) noexcept;
    [[nodiscard]] static std::string kind_name(vfs::task_kind kind);
    [[nodiscard]] static std::string state_name(vfs::task_state state);
    [[nodiscard]] static std::string format_duration(std::chrono::steady_clock::duration duration);

    [[nodiscard]] auto&
    signal_refreshed() noexcept
    {
        return signal_refreshed_;
    }

    [[nodiscard]] auto&
    signal_selection_changed() noexcept
    {
        return signal_selection_changed_;
    }

  private:
    class ModelColumns : public Glib::Object
    {
      public:
        static Glib::RefPtr<ModelColumns>
        create(const std::uint64_t id)
        {
            return Glib::make_refptr_for_instance<ModelColumns>(new ModelColumns(id));
        }

        void update(const vfs::task_info& info, const vfs::task_progress* progress,
                    const std::string& elapsed, const std::size_t queue_position);

        [[nodiscard]] auto&
        signal_changed() noexcept
        {
            return signal_changed_;
        }

        const std::uint64_t id;
        vfs::task_state state = vfs::task_state::pending;

        std::string id_text;
        std::string task_text;
        std::string state_text;
        std::string file_text;
        std::string items_text;
        std::string size_text;
        std::string done_text;
        std::string total_text;
        std::string elapsed_text;
        std::string progress_text;
        std::string percent_text;
        std::string eta_text;
        std::string speed_text;
        std::string finish_text;
        double progress_fraction = 0.0;
        bool scanning = false;

        std::optional<std::chrono::steady_clock::time_point> sample_time;
        std::uint64_t sample_done = 0;
        double rate = 0.0;

      protected:
        explicit ModelColumns(const std::uint64_t task_id)
            : Glib::ObjectBase(typeid(ModelColumns)),
              id(task_id)
        {
        }

      private:
        sigc::signal<void()> signal_changed_;
    };

    struct column_entry final
    {
        std::string key;
        Glib::RefPtr<Gtk::ColumnViewColumn> column;
        bool* visible;
        Glib::RefPtr<Gio::SimpleAction> action;
    };

    void add_columns() noexcept;
    [[nodiscard]] Glib::RefPtr<Gtk::ColumnViewColumn>
    add_label_column(const Glib::ustring& title,
                     void (task_view::*on_bind)(const Glib::RefPtr<Gtk::ListItem>&) noexcept,
                     Gtk::Align halign, bool expand) noexcept;
    void register_column(const std::string& key, const Glib::RefPtr<Gtk::ColumnViewColumn>& column,
                         bool& visible);
    void create_actions();

    void on_setup_label(const Glib::RefPtr<Gtk::ListItem>& item, Gtk::Align halign) noexcept;
    void on_setup_progress(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;

    void on_bind_task(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_id(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_state(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_file(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_progress(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_percent(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_eta(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_items(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_size(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_done(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_total(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_elapsed(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_speed(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;
    void on_bind_finish(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;

    void on_unbind_item(const Glib::RefPtr<Gtk::ListItem>& item) noexcept;

    void bind_label(const Glib::RefPtr<Gtk::ListItem>& item,
                    std::function<const std::string&(const ModelColumns&)> text) noexcept;

    void attach_context_menu(Gtk::ListItem& item, Gtk::Widget& cell);
    void on_context_menu(Gtk::ListItem& item) noexcept;

    void update(const vfs::task_manager_snapshot& snapshot);
    void rebuild(const std::vector<std::uint64_t>& ids);
    void update_action_states() noexcept;

    [[nodiscard]] Glib::RefPtr<ModelColumns> selected_row() const;

    std::shared_ptr<vfs::task_manager> task_manager_;
    std::shared_ptr<config::settings> settings_;

    Glib::RefPtr<Gio::ListStore<ModelColumns>> liststore_;
    Glib::RefPtr<Gtk::SingleSelection> selection_model_;

    std::vector<Glib::RefPtr<ModelColumns>> rows_;
    std::vector<std::uint64_t> ids_;

    Gtk::PopoverMenu popover_;
    double pointer_x_ = 0.0;
    double pointer_y_ = 0.0;

    Glib::RefPtr<Gio::SimpleActionGroup> action_group_;
    Glib::RefPtr<Gio::SimpleAction> pause_action_;
    Glib::RefPtr<Gio::SimpleAction> resume_action_;
    Glib::RefPtr<Gio::SimpleAction> stop_action_;
    Glib::RefPtr<Gio::SimpleAction> remove_action_;

    Glib::RefPtr<Gtk::ColumnViewColumn> column_task_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_id_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_state_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_file_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_progress_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_percent_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_eta_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_items_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_size_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_elapsed_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_speed_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_done_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_total_;
    Glib::RefPtr<Gtk::ColumnViewColumn> column_finish_;

    std::vector<column_entry> columns_;

    sigc::signal<void(const vfs::task_manager_snapshot&)> signal_refreshed_;
    sigc::signal<void()> signal_selection_changed_;
};
} // namespace gui
