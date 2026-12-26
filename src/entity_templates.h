#pragma once

#include <string_view>
#include <vector>

namespace px {

struct EntityTemplate {
    std::string_view group;
    std::string_view classname;
    std::string_view description;
};

// Curated point-entity class names from the games Pickaxe maps usually target.
// They are only suggestions for the class name field; any class name can be
// typed manually when spawning an entity.
const std::vector<EntityTemplate>& entityTemplates();

} // namespace px
