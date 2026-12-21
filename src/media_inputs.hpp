#pragma once
#include <filesystem>
#include <stop_token>
#include <vector>

namespace media {
using Paths = std::vector<std::filesystem::path>;
Paths expand(const Paths& inputs, std::stop_token stop = {});
}
