// SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llsnowpasteltracking.h"
#include "tracking_geometry.h"
#include "tracking_target_limits.h"
#include "llagentcamera.h"
#include "lljoint.h"
#include "llviewercamera.h"
#include "llvoavatar.h"

namespace LLSnowPastelTracking
{
namespace
{
struct AvatarLocations {
    std::array<SnowPastelTracking::Rect, 4> rects;
    std::array<bool, 4> valid {};
    float distance; bool self; LLUUID id;
};
std::vector<AvatarLocations> locations;
}
int targets(float* values, float* info)
{
    std::fill_n(values, 68 * 4, 0.f);
    std::fill_n(info, 68 * 4, 0.f);
    int index = 0;
    for (size_t slot = 0; slot < locations.size(); ++slot)
    {
        const auto& target = locations[slot];
        for (int part = 0; part < 4; ++part) {
            if (!target.valid[part]) continue;
            const auto& r = target.rects[part];
            values[index * 4] = float((r.left + r.right) * .5);
            values[index * 4 + 1] = float(1. - (r.bottom + r.top) * .5);
            values[index * 4 + 2] = float(r.right - r.left);
            values[index * 4 + 3] = float(r.top - r.bottom);
            info[index * 4] = target.distance;
            info[index * 4 + 1] = target.self ? 1.f : 0.f;
            info[index * 4 + 2] = float(part);
            info[index * 4 + 3] = float(slot);
            ++index;
        }
    }
    return index;
}
void update()
{
    locations.clear();
    auto* camera = LLViewerCamera::getInstance();
    const bool mouselook = gAgentCamera.getCameraMode() == CAMERA_MODE_MOUSELOOK;
    const LLVector3 right = -camera->getLeftAxis(), up = camera->getUpAxis();
    const glm::mat4 view_projection = get_current_projection() * get_current_modelview();
    std::array<double, 16> matrix;
    for (int col = 0; col < 4; ++col) for (int row = 0; row < 4; ++row)
        matrix[col * 4 + row] = view_projection[col][row];
    const auto point = [](const LLVector3& v) {
        return SnowPastelTracking::Point {v.mV[0], v.mV[1], v.mV[2]};
    };
    std::vector<AvatarLocations> candidates;
    for (LLCharacter* character : LLCharacter::sInstances)
    {
        auto* avatar = static_cast<LLVOAvatar*>(character);
        if (avatar->isDead() || avatar->isControlAvatar() || !avatar->isFullyLoaded() ||
            (avatar->isSelf() && mouselook)) continue;
        LLJoint* pelvis = avatar->getJoint("mPelvis");
        if (!pelvis) continue;
        const F32 distance = (pelvis->getWorldPosition() - camera->getOrigin()).length();
        if (!std::isfinite(distance) || distance > 50.f) continue;
        AvatarLocations target {};
        target.distance = distance; target.self = avatar->isSelf(); target.id = avatar->getID();
        const char* joints[] = {"mHead", "mChest", "mPelvis"};
        const LLVector3 offsets[] = {LLVector3(0, 0, .10f), LLVector3(.08f, 0, .05f), LLVector3(.08f, 0, -.12f)};
        const double widths[] = {.23, .32, .24}, heights[] = {.28, .25, .24};
        for (int part = 0; part < 3; ++part) {
            if (LLJoint* joint = avatar->getJoint(joints[part])) {
                const LLVector3 center = joint->getWorldPosition() + offsets[part] * joint->getWorldRotation();
                target.valid[part] = SnowPastelTracking::project(matrix, point(center), point(right), point(up),
                    widths[part], heights[part], target.rects[part]);
            }
        }
        // Approximate the body from its animated skeleton, excluding attachments.
        // Project offscreen joints too, so a partial body does not change its anchor.
        const char* body[] = {"mHead", "mNeck", "mChest", "mTorso", "mPelvis",
            "mShoulderLeft", "mShoulderRight", "mElbowLeft", "mElbowRight",
            "mWristLeft", "mWristRight", "mHipLeft", "mHipRight", "mKneeLeft",
            "mKneeRight", "mAnkleLeft", "mAnkleRight", "mFootLeft", "mFootRight"};
        bool initialized = false, near_plane = false;
        for (const char* name : body) if (LLJoint* joint = avatar->getJoint(name)) {
            SnowPastelTracking::Rect rect;
            const LLVector3 center = joint->getWorldPosition();
            if (!SnowPastelTracking::project(matrix, point(center), point(right), point(up), .23, .28, rect, false)) {
                near_plane = true; break;
            }
            auto& whole = target.rects[3];
            if (!initialized) { whole = rect; initialized = true; }
            else {
                whole.left = std::min(whole.left, rect.left); whole.bottom = std::min(whole.bottom, rect.bottom);
                whole.right = std::max(whole.right, rect.right); whole.top = std::max(whole.top, rect.top);
            }
        }
        const auto& whole = target.rects[3];
        target.valid[3] = initialized && !near_plane && whole.right > 0 && whole.left < 1 &&
            whole.top > 0 && whole.bottom < 1;
        if (std::any_of(target.valid.begin(), target.valid.end(), [](bool v) { return v; }))
            candidates.push_back(target);
    }
    SnowPastelTracking::limitLocations(candidates);
    locations = std::move(candidates);
}
}
