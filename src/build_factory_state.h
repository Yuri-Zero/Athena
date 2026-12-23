#pragma once

namespace v2 {
// Adds the build_factory_in_state = { factory_type = ... state = ... } effect.
// state accepts a province ID (any province in the target state) or a state
// region key from map/region.txt such as AUS_619.
void installBuildFactoryState();
}
