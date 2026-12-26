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
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <cmath>
#include <cstdint>

#include <gdkmm.h>
#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include <ztd/ztd.hxx>

#include "settings/settings.hxx"

#include "gui/task-view.hxx"

#include "vfs/task/manager.hxx"

double
gui::task_view::fraction(const vfs::task_progress& progress) noexcept
{
    double value = 0.0;
    if (progress.bytes_total > 0)
    {
        value =
            static_cast<double>(progress.bytes_done) / static_cast<double>(progress.bytes_total);
    }
    else if (progress.items_total > 0)
    {
        value =
            static_cast<double>(progress.items_done) / static_cast<double>(progress.items_total);
    }
    return std::clamp(value, 0.0, 1.0);
}

std::string
gui::task_view::kind_name(const vfs::task_kind kind)
{
    switch (kind)
    {
        case vfs::task_kind::chmod:
            return "Change Permissions";
        case vfs::task_kind::chown:
            return "Change Owner";
        case vfs::task_kind::copy:
            return "Copy";
        case vfs::task_kind::move:
            return "Move";
        case vfs::task_kind::smart:
            return "Transfer";
        case vfs::task_kind::rename:
            return "Rename";
        case vfs::task_kind::trash:
            return "Trash";
        case vfs::task_kind::trash_restore:
            return "Restore";
        case vfs::task_kind::remove:
            return "Delete";
        case vfs::task_kind::create_directory:
            return "Create Directory";
        case vfs::task_kind::create_file:
            return "Create File";
        case vfs::task_kind::create_symlink:
            return "Create Link";
        default:
            std::unreachable();
    }
}

std::string
gui::task_view::state_name(const vfs::task_state state)
{
    switch (state)
    {
        case vfs::task_state::pending:
            return "Pending";
        case vfs::task_state::running:
            return "Running";
        case vfs::task_state::paused:
            return "Paused";
        case vfs::task_state::waiting_collision:
            return "Waiting for answer";
        case vfs::task_state::finished:
            return "Finished";
        case vfs::task_state::cancelled:
            return "Cancelled";
        case vfs::task_state::error:
            return "Error";
        default:
            std::unreachable();
    }
}

std::string
gui::task_view::format_duration(const std::chrono::steady_clock::duration duration)
{
    const auto seconds = std::chrono::floor<std::chrono::seconds>(duration);
    return std::format("{:%T}", std::chrono::hh_mm_ss(seconds));
}

void
gui::task_view::ModelColumns::update(const vfs::task_info& info, const vfs::task_progress* progress,
                                     const std::string& elapsed, const std::size_t queue_position)
{
    std::string new_state = task_view::state_name(info.state);
    if (queue_position > 0 && info.state == vfs::task_state::pending)
    {
        new_state = std::format("Queued (#{})", queue_position);
    }

    std::string new_file;
    std::string new_items;
    std::string new_size;
    std::string new_done;
    std::string new_total;
    std::string new_percent;
    std::string new_progress;
    double new_fraction = 0.0;
    bool new_scanning = false;

    if (progress)
    {
        new_scanning = progress->scanning;
        new_fraction = task_view::fraction(*progress);

        if (progress->current)
        {
            new_file = progress->current->source.filename().string();
        }
        if (progress->items_total > 0)
        {
            new_items = std::format("{} / {}", progress->items_done, progress->items_total);
        }
        if (progress->bytes_total > 0)
        {
            new_done = ztd::format_filesize(progress->bytes_done, ztd::unit_system::iec);
            new_total = ztd::format_filesize(progress->bytes_total, ztd::unit_system::iec);
            new_size = std::format("{} / {}", new_done, new_total);
        }
        if (!new_scanning)
        {
            new_percent = std::format("{:.1f}", new_fraction * 100.0);
        }
        new_progress = new_scanning ? "Scanning..." : std::format("{:.0f}%", new_fraction * 100.0);
    }

    std::string new_eta;
    std::string new_speed;
    std::string new_finish;
    if (progress && info.state == vfs::task_state::running && !progress->scanning)
    {
        const bool use_bytes = progress->bytes_total > 0;
        const auto done = use_bytes ? progress->bytes_done : progress->items_done;
        const auto total = use_bytes ? progress->bytes_total : progress->items_total;
        const auto now = std::chrono::steady_clock::now();

        if (!sample_time)
        {
            sample_time = now;
            sample_done = done;
        }
        else
        {
            const auto seconds = std::chrono::duration<double>(now - *sample_time).count();
            if (seconds >= 0.5)
            {
                const auto instant =
                    done >= sample_done ? static_cast<double>(done - sample_done) / seconds : 0.0;
                rate = rate > 0.0 ? (0.3 * instant) + (0.7 * rate) : instant;
                sample_time = now;
                sample_done = done;
            }
        }

        if (rate > 0.0)
        {
            new_speed = use_bytes
                            ? std::format("{}/s",
                                          ztd::format_filesize(static_cast<std::uint64_t>(rate),
                                                               ztd::unit_system::iec))
                            : std::format("{:.1f} items/s", rate);
        }

        constexpr double max_eta_seconds = 99.0 * 3600.0;
        if (rate > 0.0 && total > done)
        {
            const auto remaining = static_cast<double>(total - done) / rate;
            if (remaining < max_eta_seconds)
            {
                const auto eta = std::chrono::seconds(static_cast<std::int64_t>(remaining));
                new_eta = format_duration(eta);

                const std::chrono::zoned_time finish{std::chrono::current_zone(),
                                                     std::chrono::floor<std::chrono::seconds>(
                                                         std::chrono::system_clock::now() + eta)};
                new_finish = eta < std::chrono::hours{24} ? std::format("{:%T}", finish)
                                                          : std::format("{:%F %T}", finish);
            }
        }
    }
    else
    {
        sample_time.reset();
        rate = 0.0;
    }

    bool changed = new_scanning;
    const auto assign = [&changed](auto& field, auto&& value)
    {
        if (field != value)
        {
            field = std::forward<decltype(value)>(value);
            changed = true;
        }
    };

    assign(state, info.state);
    assign(state_text, std::move(new_state));
    assign(id_text, std::to_string(info.id));
    assign(task_text, task_view::kind_name(info.kind));
    assign(file_text, std::move(new_file));
    assign(items_text, std::move(new_items));
    assign(size_text, std::move(new_size));
    assign(done_text, std::move(new_done));
    assign(total_text, std::move(new_total));
    assign(elapsed_text, elapsed);
    assign(progress_text, std::move(new_progress));
    assign(percent_text, std::move(new_percent));
    assign(eta_text, std::move(new_eta));
    assign(speed_text, std::move(new_speed));
    assign(finish_text, std::move(new_finish));
    assign(scanning, new_scanning);

    // TODO fix -Wfloat-equal
    // assign(progress_fraction, new_fraction);
    if (std::abs(progress_fraction - new_fraction) > 1e-6)
    {
        progress_fraction = new_fraction;
        changed = true;
    }

    if (changed)
    {
        signal_changed().emit();
    }
}

gui::task_view::task_view(const std::shared_ptr<vfs::task_manager>& task_manager,
                          const std::shared_ptr<config::settings>& settings)
    : task_manager_(task_manager),
      settings_(settings)
{
    set_enable_rubberband(false);
    set_reorderable(false);
    set_single_click_activate(false);
    add_css_class("data-table");

    liststore_ = Gio::ListStore<ModelColumns>::create();

    selection_model_ = Gtk::SingleSelection::create(liststore_);
    selection_model_->set_autoselect(false);
    selection_model_->set_can_unselect(true);
    selection_model_->signal_selection_changed().connect(
        [this](std::uint32_t, std::uint32_t)
        {
            update_action_states();
            signal_selection_changed().emit();
        });

    set_model(selection_model_);

    add_columns();
    create_actions();

    popover_.set_has_arrow(false);
    popover_.set_parent(*this);

    auto motion = Gtk::EventControllerMotion::create();
    motion->signal_motion().connect(
        [this](const double x, const double y)
        {
            pointer_x_ = x;
            pointer_y_ = y;
        });
    add_controller(motion);

    update_action_states();
}

gui::task_view::~task_view()
{
    popover_.unparent();
}

Glib::RefPtr<Gtk::ColumnViewColumn>
gui::task_view::add_label_column(
    const Glib::ustring& title,
    void (task_view::*on_bind)(const Glib::RefPtr<Gtk::ListItem>&) noexcept,
    const Gtk::Align halign, const bool expand) noexcept
{
    auto factory = Gtk::SignalListItemFactory::create();
    factory->signal_setup().connect(
        sigc::bind(sigc::mem_fun(*this, &task_view::on_setup_label), halign));
    factory->signal_bind().connect(sigc::mem_fun(*this, on_bind));
    factory->signal_unbind().connect(sigc::mem_fun(*this, &task_view::on_unbind_item));

    auto column = Gtk::ColumnViewColumn::create(title, factory);
    column->set_expand(expand);
    append_column(column);
    return column;
}

void
gui::task_view::register_column(const std::string& key,
                                const Glib::RefPtr<Gtk::ColumnViewColumn>& column, bool& visible)
{
    column->set_visible(visible);
    columns_.push_back({key, column, &visible, nullptr});
}

void
gui::task_view::apply_column_settings()
{
    for (const auto& entry : columns_)
    {
        entry.column->set_visible(*entry.visible);
        if (entry.action)
        {
            entry.action->set_state(Glib::Variant<bool>::create(*entry.visible));
        }
    }
}

void
gui::task_view::add_columns() noexcept
{
    column_task_ = add_label_column("Task", &task_view::on_bind_task, Gtk::Align::START, false);
    column_id_ = add_label_column("ID", &task_view::on_bind_id, Gtk::Align::END, false);
    column_state_ = add_label_column("State", &task_view::on_bind_state, Gtk::Align::START, false);
    column_file_ =
        add_label_column("Current File", &task_view::on_bind_file, Gtk::Align::START, true);
    { // progress
        auto factory = Gtk::SignalListItemFactory::create();
        factory->signal_setup().connect(sigc::mem_fun(*this, &task_view::on_setup_progress));
        factory->signal_bind().connect(sigc::mem_fun(*this, &task_view::on_bind_progress));
        factory->signal_unbind().connect(sigc::mem_fun(*this, &task_view::on_unbind_item));
        column_progress_ = Gtk::ColumnViewColumn::create("Progress", factory);
        column_progress_->set_expand(false);
        column_progress_->set_fixed_width(160);
        append_column(column_progress_);
    }
    column_percent_ =
        add_label_column("Percent", &task_view::on_bind_percent, Gtk::Align::END, false);
    column_eta_ = add_label_column("ETA", &task_view::on_bind_eta, Gtk::Align::END, false);
    column_items_ = add_label_column("Items", &task_view::on_bind_items, Gtk::Align::END, false);
    column_size_ = add_label_column("Size", &task_view::on_bind_size, Gtk::Align::END, false);
    column_done_ = add_label_column("Done Size", &task_view::on_bind_done, Gtk::Align::END, false);
    column_total_ =
        add_label_column("Total Size", &task_view::on_bind_total, Gtk::Align::END, false);
    column_elapsed_ =
        add_label_column("Elapsed", &task_view::on_bind_elapsed, Gtk::Align::END, false);
    column_speed_ = add_label_column("Speed", &task_view::on_bind_speed, Gtk::Align::END, false);
    column_finish_ =
        add_label_column("Estimated Finish", &task_view::on_bind_finish, Gtk::Align::END, false);

    auto& cols = settings_->dialog.task.columns;
    register_column("kind", column_task_, cols.kind);
    register_column("id", column_id_, cols.id);
    register_column("state", column_state_, cols.state);
    register_column("file", column_file_, cols.file);
    register_column("progress", column_progress_, cols.progress);
    register_column("percent", column_percent_, cols.percent);
    register_column("eta", column_eta_, cols.eta);
    register_column("items", column_items_, cols.items);
    register_column("size", column_size_, cols.size);
    register_column("done", column_done_, cols.done);
    register_column("total", column_total_, cols.total);
    register_column("elapsed", column_elapsed_, cols.elapsed);
    register_column("speed", column_speed_, cols.speed);
    register_column("finish", column_finish_, cols.finish);
}

void
gui::task_view::create_actions()
{
    const auto selected = [this](auto fn)
    {
        return [this, fn]
        {
            if (const auto id = selected_task())
            {
                fn(*task_manager_, *id);
            }
            refresh();
        };
    };

    action_group_ = Gio::SimpleActionGroup::create();
    pause_action_ = action_group_->add_action(
        "pause",
        selected([](vfs::task_manager& manager, const std::uint64_t id) { manager.pause(id); }));
    resume_action_ = action_group_->add_action(
        "resume",
        selected([](vfs::task_manager& manager, const std::uint64_t id) { manager.resume(id); }));
    stop_action_ = action_group_->add_action(
        "stop",
        selected([](vfs::task_manager& manager, const std::uint64_t id) { manager.stop(id); }));
    remove_action_ = action_group_->add_action(
        "remove",
        selected([](vfs::task_manager& manager, const std::uint64_t id) { manager.remove(id); }));

    insert_action_group("task", action_group_);

    auto menu = Gio::Menu::create();
    menu->append("Pause", "task.pause");
    menu->append("Resume", "task.resume");
    menu->append("Cancel", "task.stop");
    menu->append("Remove", "task.remove");

    auto columns_menu = Gio::Menu::create();
    for (std::size_t i = 0; i < columns_.size(); ++i)
    {
        auto& entry = columns_[i];
        const auto name = std::format("column-{}", entry.key);

        entry.action = Gio::SimpleAction::create_bool(name, *entry.visible);
        entry.action->signal_activate().connect(
            [this, i](const Glib::VariantBase&)
            {
                auto& e = columns_[i];
                *e.visible = !*e.visible;
                e.column->set_visible(*e.visible);
                e.action->set_state(Glib::Variant<bool>::create(*e.visible));
            });
        action_group_->add_action(entry.action);

        columns_menu->append(entry.column->get_title(), std::format("task.{}", name));
    }
    menu->append_submenu("Columns", columns_menu);

    popover_.set_menu_model(menu);
}

void
gui::task_view::on_setup_label(const Glib::RefPtr<Gtk::ListItem>& item,
                               const Gtk::Align halign) noexcept
{
    auto* label = Gtk::make_managed<Gtk::Label>("", halign);

    label->set_halign(Gtk::Align::FILL);
    label->set_hexpand(true);
    label->set_xalign(halign == Gtk::Align::END ? 1.0 : 0.0);
    label->set_ellipsize(Pango::EllipsizeMode::END);

    attach_context_menu(*item, *label);
    item->set_child(*label);
}

void
gui::task_view::on_setup_progress(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    auto* bar = Gtk::make_managed<Gtk::ProgressBar>();
    bar->set_show_text(true);
    bar->set_halign(Gtk::Align::FILL);
    bar->set_hexpand(true);
    bar->set_valign(Gtk::Align::CENTER);

    attach_context_menu(*item, *bar);
    item->set_child(*bar);
}

void
gui::task_view::bind_label(const Glib::RefPtr<Gtk::ListItem>& item,
                           std::function<const std::string&(const ModelColumns&)> text) noexcept
{
    auto col = std::dynamic_pointer_cast<ModelColumns>(item->get_item());
    if (!col)
    {
        return;
    }

    auto* label = dynamic_cast<Gtk::Label*>(item->get_child());
    if (!label)
    {
        return;
    }

    auto update_label = [label, col, text = std::move(text)]() { label->set_text(text(*col)); };

    update_label();

    auto connection =
        std::make_unique<sigc::connection>(col->signal_changed().connect(update_label));

    item->set_data("connection",
                   connection.release(),
                   [](void* data) { delete static_cast<sigc::connection*>(data); });
}

void
gui::task_view::on_bind_task(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.task_text; });
}

void
gui::task_view::on_bind_id(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.id_text; });
}

void
gui::task_view::on_bind_state(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.state_text; });
}

void
gui::task_view::on_bind_file(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.file_text; });
}

void
gui::task_view::on_bind_percent(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item,
               [](const ModelColumns& row) -> const std::string& { return row.percent_text; });
}

void
gui::task_view::on_bind_eta(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.eta_text; });
}

void
gui::task_view::on_bind_items(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.items_text; });
}

void
gui::task_view::on_bind_size(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.size_text; });
}

void
gui::task_view::on_bind_done(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.done_text; });
}

void
gui::task_view::on_bind_total(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.total_text; });
}

void
gui::task_view::on_bind_elapsed(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item,
               [](const ModelColumns& row) -> const std::string& { return row.elapsed_text; });
}

void
gui::task_view::on_bind_speed(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.speed_text; });
}

void
gui::task_view::on_bind_finish(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    bind_label(item, [](const ModelColumns& row) -> const std::string& { return row.finish_text; });
}

void
gui::task_view::on_bind_progress(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    auto col = std::dynamic_pointer_cast<ModelColumns>(item->get_item());
    if (!col)
    {
        return;
    }

    auto* bar = dynamic_cast<Gtk::ProgressBar*>(item->get_child());
    if (!bar)
    {
        return;
    }

    auto update_bar = [bar, col]()
    {
        bar->set_text(col->progress_text);
        if (col->scanning)
        {
            bar->pulse();
        }
        else
        {
            bar->set_fraction(col->progress_fraction);
        }
    };

    update_bar();

    auto connection = std::make_unique<sigc::connection>(col->signal_changed().connect(update_bar));

    item->set_data("connection",
                   connection.release(),
                   [](void* data) { delete static_cast<sigc::connection*>(data); });
}

void
gui::task_view::on_unbind_item(const Glib::RefPtr<Gtk::ListItem>& item) noexcept
{
    auto* connection = static_cast<sigc::connection*>(item->get_data("connection"));
    if (connection)
    {
        connection->disconnect();
    }
    item->set_data("connection", nullptr);
}

void
gui::task_view::attach_context_menu(Gtk::ListItem& item, Gtk::Widget& cell)
{
    auto click = Gtk::GestureClick::create();
    click->set_button(GDK_BUTTON_SECONDARY);
    click->signal_pressed().connect([this, list_item = &item](int, double, double)
                                    { on_context_menu(*list_item); });
    cell.add_controller(click);
}

void
gui::task_view::on_context_menu(Gtk::ListItem& item) noexcept
{
    selection_model_->set_selected(item.get_position());
    update_action_states();

    popover_.set_pointing_to(Gdk::Rectangle(static_cast<std::int32_t>(pointer_x_),
                                            static_cast<std::int32_t>(pointer_y_),
                                            1,
                                            1));
    popover_.popup();
}

Glib::RefPtr<gui::task_view::ModelColumns>
gui::task_view::selected_row() const
{
    return std::dynamic_pointer_cast<ModelColumns>(selection_model_->get_selected_item());
}

std::optional<std::uint64_t>
gui::task_view::selected_task() const
{
    if (const auto row = selected_row())
    {
        return row->id;
    }
    return std::nullopt;
}

std::optional<vfs::task_state>
gui::task_view::selected_state() const
{
    if (const auto row = selected_row())
    {
        return row->state;
    }
    return std::nullopt;
}

void
gui::task_view::update_action_states() noexcept
{
    const auto state = selected_state();

    const bool can_pause =
        state && (*state == vfs::task_state::pending || *state == vfs::task_state::running);
    pause_action_->set_enabled(can_pause);
    resume_action_->set_enabled(state && *state == vfs::task_state::paused);
    stop_action_->set_enabled(state.has_value());
    remove_action_->set_enabled(state.has_value());
}

void
gui::task_view::refresh()
{
    const auto snapshot = task_manager_->snapshot();
    update(snapshot);
    signal_refreshed().emit(snapshot);
}

void
gui::task_view::rebuild(const std::vector<std::uint64_t>& ids)
{
    const auto selected = selected_task();

    std::unordered_map<std::uint64_t, Glib::RefPtr<ModelColumns>> existing;
    for (const auto& row : rows_)
    {
        existing.emplace(row->id, row);
    }

    std::vector<Glib::RefPtr<ModelColumns>> rows;
    rows.reserve(ids.size());
    for (const auto id : ids)
    {
        const auto it = existing.find(id);
        rows.push_back(it != existing.end() ? it->second : ModelColumns::create(id));
    }

    liststore_->splice(0, liststore_->get_n_items(), rows);
    rows_ = std::move(rows);
    ids_ = ids;

    if (selected)
    {
        const auto it = std::ranges::find(ids_, *selected);
        if (it != ids_.end())
        {
            selection_model_->set_selected(static_cast<std::uint32_t>(it - ids_.begin()));
        }
    }
}

void
gui::task_view::update(const vfs::task_manager_snapshot& snapshot)
{
    std::vector<std::uint64_t> ids;
    ids.reserve(snapshot.queued.size() + 1);
    if (snapshot.active)
    {
        ids.push_back(snapshot.active->id);
    }
    for (const auto& queued : snapshot.queued)
    {
        ids.push_back(queued.id);
    }

    if (ids != ids_)
    {
        rebuild(ids);
    }

    std::size_t index = 0;
    if (snapshot.active)
    {
        const auto& active = *snapshot.active;
        rows_[index++]->update(active, &active.progress, format_duration(active.running_time), 0);
    }
    for (const auto& queued : snapshot.queued)
    {
        rows_[index++]->update(queued, nullptr, format_duration({}), queued.position);
    }

    update_action_states();
}
