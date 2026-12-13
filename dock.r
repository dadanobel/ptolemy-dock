/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "Types.r"
resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, canBackground,
    multiFinderAware, backgroundAndForeground, getFrontClicks, ignoreChildDiedEvents,
    is32BitCompatible, isHighLevelEventAware, onlyLocalHLEvents, notStationeryAware,
    dontUseTextEditServices, reserved, reserved, reserved,
    1024 * 1024, 768 * 1024
};
data 'vers' (1) {
    $"01008000000003312e3011312e302c2050746f6c656d7920446f636b"
};
#include "dock-icon.r"
