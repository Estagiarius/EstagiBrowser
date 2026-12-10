/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_MEMORYGOVERNOR_HPP
#define ESTAGIBROWSER_CORE_MEMORYGOVERNOR_HPP

#include "estagibrowser/core/TabManager.hpp"

#include <stdint.h>
#include <vector>

namespace estagibrowser {
namespace core {

struct RamPolicyConfig {
    int softLimitMb;
    int hardLimitMb;
    int hysteresisTargetMb;
    int emergencyLimitMb;
    int maxLiveTabs;
    int estimatedTabMb;

    RamPolicyConfig()
        : softLimitMb(560),
          hardLimitMb(680),
          hysteresisTargetMb(520),
          emergencyLimitMb(760),
          maxLiveTabs(3),
          estimatedTabMb(135) {}
};

enum MemoryAction {
    MemActionNone = 0,
    MemActionTrimModerate = 1,
    MemActionDiscardTabs = 2,
    MemActionEmergencyDiscardAll = 3
};

struct MemoryDecision {
    MemoryAction action;
    bool trimModerate;
    bool trimCritical;
    std::vector<int64_t> tabsToDiscard;
    int combinedMb;

    MemoryDecision()
        : action(MemActionNone),
          trimModerate(false),
          trimCritical(false),
          combinedMb(0) {}
};

class MemoryGovernor {
public:
    MemoryGovernor();

    void setConfig(const RamPolicyConfig& cfg);
    void setHardLimitMb(int hardLimitMb);
    void setMaxLiveTabs(int maxLiveTabs);
    const RamPolicyConfig& config() const { return cfg_; }

    MemoryDecision evaluate(int64_t uiRssKb, int64_t engineRssKb, const TabManager& tabs) const;

    static int64_t readProcessRssKb(int64_t pid);

private:
    RamPolicyConfig cfg_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_MEMORYGOVERNOR_HPP
