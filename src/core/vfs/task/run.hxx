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

#include "vfs/task/context.hxx"
#include "vfs/task/tasks.hxx"

namespace vfs
{
void run_task(const vfs::chmod_task& task, const vfs::task_context& ctx);
void run_task(const vfs::chown_task& task, const vfs::task_context& ctx);
void run_task(const vfs::copy_task& task, const vfs::task_context& ctx);
void run_task(const vfs::move_task& task, const vfs::task_context& ctx);
void run_task(const vfs::smart_task& task, const vfs::task_context& ctx);
void run_task(const vfs::rename_task& task, const vfs::task_context& ctx);
void run_task(const vfs::trash_task& task, const vfs::task_context& ctx);
void run_task(const vfs::trash_restore_task& task, const vfs::task_context& ctx);
void run_task(const vfs::remove_task& task, const vfs::task_context& ctx);
void run_task(const vfs::create_directory_task& task, const vfs::task_context& ctx);
void run_task(const vfs::create_file_task& task, const vfs::task_context& ctx);
void run_task(const vfs::create_symlink_task& task, const vfs::task_context& ctx);
} // namespace vfs
