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
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <cerrno>
#include <cstddef>

#include <sys/stat.h>
#include <sys/types.h>

#include <ztd/ztd.hxx>

#include "vfs/task/run.hxx"
#include "vfs/task/transfer.hxx"
#include "vfs/task/walk.hxx"
#include "vfs/trash-can.hxx"

#include "vfs/utils/wrappers.hxx"

namespace
{
[[nodiscard]] bool
is_real_directory(const std::filesystem::path& path) noexcept
{
    std::error_code ec;
    return std::filesystem::is_directory(std::filesystem::symlink_status(path, ec));
}

[[nodiscard]] bool
same_type(const ztd::lstat& a, const ztd::lstat& b) noexcept
{
    return (a.mode() & S_IFMT) == (b.mode() & S_IFMT);
}

[[nodiscard]] bool
is_inside(const std::filesystem::path& path, const std::filesystem::path& dir)
{
    std::error_code ec;
    const auto p = std::filesystem::weakly_canonical(path, ec);
    if (ec)
    {
        return false;
    }
    const auto d = std::filesystem::weakly_canonical(dir, ec);
    if (ec)
    {
        return false;
    }
    const auto rel = p.lexically_relative(d);
    return !rel.empty() && *rel.begin() != "..";
}

template<typename Fn>
void
for_each_path(const vfs::task_context& ctx, const std::span<const std::filesystem::path> paths,
              Fn&& fn)
{
    ctx.progress.add_total(paths.size(), 0);

    for (const auto& path : paths)
    {
        if (!ctx.control.checkpoint())
        {
            return;
        }
        ctx.progress.run_tracked(path, [&] { fn(path); });
    }
}

template<typename Fn>
void
for_each_path(const vfs::task_context& ctx, const std::filesystem::path& path, Fn&& fn)
{
    for_each_path(ctx,
                  std::span<const std::filesystem::path>(&path, 1),
                  [&](const std::filesystem::path&) { fn(); });
}

enum class entry_action : std::uint8_t
{
    proceed,
    skip,
    merge,
    stop,
};

struct entry_decision final
{
    entry_action action;
    std::filesystem::path destination;
    vfs::transfer_options options;
};

class collision_policy final
{
  public:
    explicit collision_policy(const vfs::task_context& ctx) noexcept : ctx_(ctx) {}

    [[nodiscard]] entry_decision
    resolve(const std::filesystem::path& source, const std::filesystem::path& destination,
            const vfs::entry_info& info)
    {
        if (!info.destination)
        {
            return {entry_action::proceed, destination, {}};
        }

        const bool mergeable = info.source.is_directory() && info.destination_is_directory;

        // directory merge
        if (mergeable && source.filename() == destination.filename())
        {
            return {entry_action::merge, destination, {}};
        }

        // previous 'all' choice for this task
        if (sticky_ == vfs::collision_resolve::overwrite_all)
        {
            return {entry_action::proceed, destination, {.overwrite = true}};
        }
        if (sticky_ == vfs::collision_resolve::skip_all)
        {
            return {entry_action::skip, destination, {}};
        }

        const auto answer = ctx_.prompt(source, destination);
        switch (answer.action)
        {
            case vfs::collision_resolve::overwrite_all:
                sticky_ = answer.action;
                [[fallthrough]];
            case vfs::collision_resolve::overwrite:
                return {entry_action::proceed, destination, {.overwrite = true}};
            case vfs::collision_resolve::skip_all:
                sticky_ = answer.action;
                [[fallthrough]];
            case vfs::collision_resolve::skip:
                return {entry_action::skip, destination, {}};
            case vfs::collision_resolve::rename:
                return {entry_action::proceed, answer.new_name, {}};
            case vfs::collision_resolve::merge:
                if (!mergeable)
                {
                    throw std::filesystem::filesystem_error(
                        "Can only merge directories",
                        source,
                        destination,
                        std::make_error_code(std::errc::not_supported));
                }
                return {entry_action::merge, destination, {}};
            case vfs::collision_resolve::cancel:
                break;
        }
        return {entry_action::stop, destination, {}};
    }

  private:
    const vfs::task_context& ctx_;
    std::optional<vfs::collision_resolve> sticky_;
};

enum class transfer_mode : std::uint8_t
{
    copy,
    move,
    smart,
};

[[nodiscard]] std::vector<std::filesystem::path>
normalised_sources(const std::span<const std::filesystem::path> sources)
{
    std::vector<std::filesystem::path> result;
    result.reserve(sources.size());
    for (const auto& source : sources)
    {
        result.push_back(source.has_filename() ? source : source.parent_path());
    }
    return result;
}

// shared copy / move code
class transfer_job final
{
  public:
    transfer_job(const transfer_mode mode, const std::span<const std::filesystem::path> sources,
                 const std::filesystem::path& destination, const vfs::task_context& ctx)
        : mode_(mode),
          sources_(normalised_sources(sources)),
          destination_(destination),
          ctx_(ctx),
          policy_(ctx)
    {
    }

    void
    run()
    {
        validate();

        const auto totals = vfs::task_scan(ctx_, sources_, {.count_bytes = true});
        if (!totals)
        {
            return;
        }

        if (mode_ == transfer_mode::smart)
        {
            if (const auto id = vfs::utils::mount_id(destination_, vfs::symlink_mode::follow))
            {
                destination_mount_ = *id;
            }
        }

        for (const auto [idx, source] : std::views::enumerate(sources_))
        {
            process(source,
                    destination_ / source.filename(),
                    (*totals)[static_cast<std::size_t>(idx)],
                    mode_for(source));
        }
    }

  private:
    [[nodiscard]] transfer_mode
    mode_for(const std::filesystem::path& source) const noexcept
    {
        if (mode_ != transfer_mode::smart)
        {
            return mode_;
        }

        if (!destination_mount_)
        {
            return transfer_mode::copy;
        }

        const auto source_mount = vfs::utils::mount_id(source, vfs::symlink_mode::no_follow);
        return source_mount && *source_mount == *destination_mount_ ? transfer_mode::move
                                                                    : transfer_mode::copy;
    }

    void
    validate() const
    {
        if (!std::filesystem::exists(destination_))
        {
            throw std::filesystem::filesystem_error(
                "Destination path does not exist",
                destination_,
                std::make_error_code(std::errc::no_such_file_or_directory));
        }

        if (!std::filesystem::is_directory(destination_))
        {
            throw std::filesystem::filesystem_error(
                "Destination is not a directory",
                destination_,
                std::make_error_code(std::errc::not_a_directory));
        }

        for (const auto& source : sources_)
        {
            if (is_real_directory(source) && is_inside(destination_, source))
            {
                std::string_view verb;
                switch (mode_)
                {
                    case transfer_mode::copy:
                        verb = "copy";
                        break;
                    case transfer_mode::move:
                        verb = "move";
                        break;
                    case transfer_mode::smart:
                        verb = "transfer";
                        break;
                    default:
                        std::unreachable();
                }

                throw std::filesystem::filesystem_error(
                    std::format("Cannot {} a directory into itself", verb),
                    source,
                    destination_,
                    std::make_error_code(std::errc::invalid_argument));
            }
        }
    }

    void
    process(const std::filesystem::path& source, const std::filesystem::path& destination,
            const std::optional<vfs::scan_totals>& totals, const transfer_mode mode)
    {
        if (!ctx_.control.checkpoint())
        {
            return;
        }

        auto info = vfs::transfer::inspect(source, destination);

        const auto decision = policy_.resolve(source, destination, info);
        switch (decision.action)
        {
            case entry_action::stop:
                return;
            case entry_action::skip:
                vfs::transfer::skip(source, ctx_, totals);
                return;
            case entry_action::merge:
                descend(source, decision.destination, mode);
                return;
            case entry_action::proceed:
                break;
        }

        if (decision.destination != destination)
        {
            info.set_destination(decision.destination);
        }

        auto options = decision.options;
        options.known_totals = totals;

        const auto status =
            mode == transfer_mode::copy
                ? vfs::transfer::copy_entry(source, decision.destination, info, options, ctx_)
                : vfs::transfer::move_entry(source, decision.destination, info, options, ctx_);
        if (status == vfs::transfer_status::needs_recursion)
        {
            descend(source, decision.destination, mode);
        }
    }

    void
    descend(const std::filesystem::path& source, const std::filesystem::path& destination,
            const transfer_mode mode)
    {
        vfs::transfer::enter_directory(source, destination, ctx_);

        std::vector<std::filesystem::path> children;
        for (const auto& entry : std::filesystem::directory_iterator(source))
        {
            children.push_back(entry.path());
        }

        for (const auto& child : children)
        {
            if (!ctx_.control.checkpoint())
            {
                return;
            }
            process(child, destination / child.filename(), std::nullopt, mode);
        }

        std::error_code ec;
        if (mode == transfer_mode::move && std::filesystem::is_empty(source, ec))
        {
            std::filesystem::remove(source);
        }
    }

    transfer_mode mode_;
    std::vector<std::filesystem::path> sources_;
    std::filesystem::path destination_;
    const vfs::task_context& ctx_;
    collision_policy policy_;
    std::optional<std::uint64_t> destination_mount_;
};
} // namespace

void
vfs::run_task(const vfs::chmod_task& task, const vfs::task_context& ctx)
{
    if (!vfs::task_scan(ctx, task.paths, {.recursive = task.recursive}))
    {
        return;
    }

    for (const auto& root : task.paths)
    {
        const bool completed = vfs::task_walk(
            root,
            {.recursive = task.recursive},
            ctx.control,
            [&](const std::filesystem::path& path, const std::filesystem::file_status& status)
            {
                ctx.progress.run_tracked(
                    path,
                    [&]
                    {
                        if (path == root || !std::filesystem::is_symlink(status))
                        {
                            std::filesystem::permissions(path, task.mode, task.opts);
                        }
                    });
            });
        if (!completed)
        {
            return;
        }
    }
}

void
vfs::run_task(const vfs::chown_task& task, const vfs::task_context& ctx)
{
    if (task.user.empty() && task.group.empty())
    {
        throw std::runtime_error("No user or group");
    }

    auto uid = static_cast<::uid_t>(-1);
    auto gid = static_cast<::gid_t>(-1);

    if (!task.user.empty())
    {
        const auto pw = ztd::passwd::create(task.user);
        if (!pw)
        {
            throw std::runtime_error(std::format("Invalid user name: {}", task.user));
        }
        uid = pw->uid();
    }
    if (!task.group.empty())
    {
        const auto gr = ztd::group::create(task.group);
        if (!gr)
        {
            throw std::runtime_error(std::format("Invalid group name: {}", task.group));
        }
        gid = gr->gid();
    }

    if (!vfs::task_scan(ctx, task.paths, {.recursive = task.recursive}))
    {
        return;
    }

    for (const auto& root : task.paths)
    {
        const bool completed = vfs::task_walk(
            root,
            {.recursive = task.recursive},
            ctx.control,
            [&](const std::filesystem::path& path, const std::filesystem::file_status&)
            {
                ctx.progress.run_tracked(
                    //
                    path,
                    [&]
                    {
                        if (const auto ec = vfs::utils::lchown(path, uid, gid))
                        {
                            throw std::filesystem::filesystem_error("Failed to change ownership",
                                                                    path,
                                                                    ec);
                        }
                    });
            });
        if (!completed)
        {
            return;
        }
    }
}

void
vfs::run_task(const vfs::copy_task& task, const vfs::task_context& ctx)
{
    transfer_job job(transfer_mode::copy, task.sources, task.destination, ctx);
    job.run();
}

void
vfs::run_task(const vfs::move_task& task, const vfs::task_context& ctx)
{
    transfer_job job(transfer_mode::move, task.sources, task.destination, ctx);
    job.run();
}

void
vfs::run_task(const vfs::smart_task& task, const vfs::task_context& ctx)
{
    transfer_job job(transfer_mode::smart, task.sources, task.destination, ctx);
    job.run();
}

void
vfs::run_task(const vfs::rename_task& task, const vfs::task_context& ctx)
{
    auto info = vfs::transfer::inspect(task.source, task.destination);
    if (info.destination && !same_type(info.source, *info.destination))
    {
        throw std::filesystem::filesystem_error("Cannot change type with rename",
                                                task.source,
                                                task.destination,
                                                std::make_error_code(std::errc::not_supported));
    }

    ctx.progress.add_total(1, 0);
    if (!ctx.control.checkpoint())
    {
        return;
    }

    collision_policy policy(ctx);
    const auto decision = policy.resolve(task.source, task.destination, info);
    switch (decision.action)
    {
        case entry_action::stop:
            return;
        case entry_action::skip:
            ctx.progress.mark_done(1, 0);
            return;
        case entry_action::merge:
            throw std::filesystem::filesystem_error("Cannot merge directories with rename",
                                                    task.source,
                                                    decision.destination,
                                                    std::make_error_code(std::errc::not_supported));
        case entry_action::proceed:
            break;
    }

    if (decision.destination != task.destination)
    {
        info.set_destination(decision.destination);
    }

    ctx.progress.run_tracked(
        task.source,
        [&]
        {
            vfs::transfer::rename_entry(task.source,
                                        decision.destination,
                                        info,
                                        decision.options.overwrite);
        },
        decision.destination);
}

void
vfs::run_task(const vfs::trash_task& task, const vfs::task_context& ctx)
{
    for_each_path(ctx,
                  task.paths,
                  [](const std::filesystem::path& path)
                  {
                      const auto ec = vfs::trash(path);
                      if (ec)
                      {
                          throw std::filesystem::filesystem_error("Failed to trash", path, ec);
                      }
                  });
}

void
vfs::run_task(const vfs::trash_restore_task& task, const vfs::task_context& ctx)
{
    for_each_path(
        ctx,
        task.paths,
        [](const std::filesystem::path& path)
        {
            const auto ec = vfs::trash_restore(path);
            if (ec)
            {
                throw std::filesystem::filesystem_error("Failed to restore from trash", path, ec);
            }
        });
}

void
vfs::run_task(const vfs::remove_task& task, const vfs::task_context& ctx)
{
    if (!vfs::task_scan(ctx, task.paths))
    {
        return;
    }

    for (const auto& root : task.paths)
    {
        const bool completed = vfs::task_walk(
            root,
            {.order = vfs::walk_order::post},
            ctx.control,
            [&](const std::filesystem::path& path, const std::filesystem::file_status&)
            { ctx.progress.run_tracked(path, [&] { std::filesystem::remove(path); }); });
        if (!completed)
        {
            return;
        }
    }
}

void
vfs::run_task(const vfs::create_directory_task& task, const vfs::task_context& ctx)
{
    for_each_path(ctx, task.path, [&] { std::filesystem::create_directories(task.path); });
}

void
vfs::run_task(const vfs::create_file_task& task, const vfs::task_context& ctx)
{
    for_each_path(ctx,
                  task.path,
                  [&]
                  {
                      if (task.path.has_parent_path())
                      {
                          std::filesystem::create_directories(task.path.parent_path());
                      }

                      errno = 0;
                      const std::ofstream out(task.path, std::ios::noreplace);
                      if (!out)
                      {
                          const auto ec = vfs::utils::stream_error();
                          throw std::filesystem::filesystem_error(ec == std::errc::file_exists
                                                                      ? "Path already exists"
                                                                      : "Failed to create file",
                                                                  task.path,
                                                                  ec);
                      }
                  });
}

void
vfs::run_task(const vfs::create_symlink_task& task, const vfs::task_context& ctx)
{
    for_each_path(ctx,
                  task.name,
                  [&] { vfs::transfer::make_symlink(task.target, task.name, task.force); });
}
