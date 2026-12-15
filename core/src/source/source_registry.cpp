#include "wakaru/source/source_interface.hpp"

#include <algorithm>

namespace wakaru::source {

void SourceRegistry::register_source(std::shared_ptr<ISource> source) {
    if (!source) return;
    sources_[std::string(source->source_id())] = std::move(source);
}

bool SourceRegistry::unregister_source(std::string_view source_id) {
    return sources_.erase(std::string(source_id)) > 0;
}

std::shared_ptr<ISource> SourceRegistry::get(std::string_view source_id) const {
    const auto it = sources_.find(std::string(source_id));
    return (it == sources_.end()) ? nullptr : it->second;
}

std::vector<std::shared_ptr<ISource>> SourceRegistry::list_all() const {
    std::vector<std::shared_ptr<ISource>> out;
    out.reserve(sources_.size());
    for (const auto& [_, src] : sources_) {
        out.push_back(src);
    }
    std::sort(out.begin(), out.end(),
              [](const std::shared_ptr<ISource>& a, const std::shared_ptr<ISource>& b) {
                  return a->source_id() < b->source_id();
              });
    return out;
}

}  // namespace wakaru::source
