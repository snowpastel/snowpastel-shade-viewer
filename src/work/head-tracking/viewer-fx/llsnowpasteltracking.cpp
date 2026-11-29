// SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llsnowpasteltracking.h"
#include "head_tracking_math.h"
#include "llagentcamera.h"
#include "lljoint.h"
#include "llrendertarget.h"
#include "llviewercamera.h"
#include "llviewershadermgr.h"
#include "llviewertexture.h"
#include "llvoavatarself.h"

namespace LLSnowPastelTracking
{
namespace
{
bool show_frame = false;
void quad(float left, float bottom, float right, float top)
{
    gGL.vertex2f(left, bottom); gGL.vertex2f(right, bottom); gGL.vertex2f(right, top);
    gGL.vertex2f(left, bottom); gGL.vertex2f(right, top); gGL.vertex2f(left, top);
}
}
bool enabled() { return show_frame; }
void setEnabled(bool on) { show_frame = on; }

void render(LLRenderTarget& world)
{
    if (!show_frame || !isAgentAvatarValid() || gAgentAvatarp->isDead() ||
        gAgentCamera.getCameraMode() == CAMERA_MODE_MOUSELOOK ||
        world.getWidth() <= 0 || world.getHeight() <= 0) return;
    LLJoint* head = gAgentAvatarp->getJoint("mHead");
    if (!head) return;
    auto* camera = LLViewerCamera::getInstance();
    // mHead is near the base of the head. Offset toward the middle of the skull.
    const LLVector3 center = head->getWorldPosition() +
        LLVector3(0.f, 0.f, .10f) * head->getWorldRotation();
    const F32 distance = (center - camera->getOrigin()).length();
    if (!std::isfinite(distance) || distance > 50.f) return;
    const LLVector3 right = -camera->getLeftAxis();
    const LLVector3 up = camera->getUpAxis();
    const glm::mat4 view_projection = get_current_projection() * get_current_modelview();
    std::array<double, 16> matrix;
    for (int col = 0; col < 4; ++col) for (int row = 0; row < 4; ++row)
        matrix[col * 4 + row] = view_projection[col][row];
    const auto point = [](const LLVector3& v) {
        return SnowPastelTracking::Point {v.mV[0], v.mV[1], v.mV[2]};
    };
    SnowPastelTracking::Rect rect;
    if (!SnowPastelTracking::project(matrix, point(center), point(right), point(up), .23, .28, rect)) return;

    // Draw four solid bars into the world target. This keeps the frame in saved
    // world snapshots without ever painting over HUD attachments or Viewer UI.
    gGL.flush();
    world.bindTarget();
    LLGLDepthTest depth(GL_FALSE, GL_FALSE);
    LLGLDisable blend(GL_BLEND);
    LLGLDisable cull(GL_CULL_FACE);
    gGL.matrixMode(LLRender::MM_PROJECTION); gGL.pushMatrix(); gGL.loadIdentity();
    gGL.matrixMode(LLRender::MM_MODELVIEW); gGL.pushMatrix(); gGL.loadIdentity();
    gUIProgram.bind();
    gGL.getTexUnit(0)->bind(LLViewerFetchedTexture::sWhiteImagep);
    gGL.setColorMask(true, false);
    gGL.color4f(1.f, .85f, .1f, 1.f);
    const float left = float(rect.left * 2 - 1), right_edge = float(rect.right * 2 - 1);
    const float bottom = float(rect.bottom * 2 - 1), top = float(rect.top * 2 - 1);
    const float stroke = std::max(2.f, world.getHeight() / 540.f);
    const float dx = std::min(stroke * 2 / world.getWidth(), (right_edge - left) * .5f);
    const float dy = std::min(stroke * 2 / world.getHeight(), (top - bottom) * .5f);
    gGL.begin(LLRender::TRIANGLES);
    quad(left, bottom, right_edge, bottom + dy);
    quad(left, top - dy, right_edge, top);
    quad(left, bottom + dy, left + dx, top - dy);
    quad(right_edge - dx, bottom + dy, right_edge, top - dy);
    gGL.end(); gGL.flush();
    gGL.setColorMask(true, true);
    gGL.color4f(1.f, 1.f, 1.f, 1.f);
    gUIProgram.unbind();
    gGL.matrixMode(LLRender::MM_PROJECTION); gGL.popMatrix();
    gGL.matrixMode(LLRender::MM_MODELVIEW); gGL.popMatrix();
    world.flush();
}
}
