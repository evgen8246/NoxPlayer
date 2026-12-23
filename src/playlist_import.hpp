#pragma once

#include "media_inputs.hpp"
#include "playlist_model.hpp"

namespace media {
// Resolve relative paths before handing work to another thread.
Paths resolve_inputs(const std::vector<std::wstring>& paths);
PlaylistBatch prepare_import(const Paths& inputs, bool append, std::stop_token stop = {});
}
