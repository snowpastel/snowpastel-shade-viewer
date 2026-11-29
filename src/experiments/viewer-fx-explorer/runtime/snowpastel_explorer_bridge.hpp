// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <deque>
#include <filesystem>
#include <string>
#include <vector>
namespace snowpastel::explorer
{
enum command_type { select_preset=1, previous=2, next=3, enable=4, show_effect=5 };
struct command { int type; std::string path; bool enabled; };
// SL UI and ReShade share the GL owner thread. Commands run at the next normal
// world render, never from a capture runtime or while native loading is busy.
inline std::deque<command> commands;
inline std::vector<std::filesystem::path> effect_roots;
inline std::string detail_filter;
inline bool enqueue(command cmd)
{
    if (commands.size() >= 16) return false;
    commands.push_back(std::move(cmd));return true;
}
}
