#pragma once
#include <filesystem>
#include <vector>

namespace media {
using Paths = std::vector<std::filesystem::path>;
Paths expand(const Paths& inputs);
}
