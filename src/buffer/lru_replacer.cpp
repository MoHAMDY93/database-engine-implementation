#include "database_engine/buffer/lru_replacer.h"
#include <iterator>

void LRUReplacer::Insert(FrameId frame_id) {
    auto it = frame_map.find(frame_id);
    if (it != frame_map.end()) {
        lru_list.splice(
            lru_list.end(),
            lru_list,
            it->second
        );
        return;
    }
    lru_list.push_back(frame_id);
    frame_map[frame_id] = std::prev(lru_list.end());
}

void LRUReplacer::Remove(FrameId frame_id) {
    auto it = frame_map.find(frame_id);
    if (it != frame_map.end()) {
        lru_list.erase(it->second);
        frame_map.erase(it);
    }
}

std::optional<FrameId> LRUReplacer::Evict() {
    if (lru_list.empty()) {
        return std::nullopt;
    }
    FrameId victim = lru_list.front();
    frame_map.erase(victim);
    lru_list.pop_front();
    return victim;
}
