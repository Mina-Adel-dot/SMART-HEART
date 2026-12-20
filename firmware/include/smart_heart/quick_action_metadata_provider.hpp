#pragma once

#include "smart_heart/quick_action_queue.hpp"

#include <string>

namespace smart_heart {
namespace core {

// Supplies trusted identity and time metadata. Implementations must leave the
// output untouched when metadata cannot be established.
class IQuickActionMetadataProvider {
public:
    virtual ~IQuickActionMetadataProvider() {}
    virtual bool create(const std::string& quickActionId,
                        QuickActionEvent& event) const = 0;
};

}  // namespace core
}  // namespace smart_heart
