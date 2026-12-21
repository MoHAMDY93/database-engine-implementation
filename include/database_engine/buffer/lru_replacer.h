#pragma once

#include "database_engine/constants.h"
#include <list>
#include <unordered_map>
#include <optional>

class LRUReplacer {
private:
    std::list<FrameId> lru_list;
    std::unordered_map<
        FrameId,
        std::list<FrameId>::iterator
    > frame_map;
public:
    LRUReplacer() = default;

    void Insert(FrameId frame_id);
    void Remove(FrameId frame_id);
    std::optional<FrameId> Evict();
};