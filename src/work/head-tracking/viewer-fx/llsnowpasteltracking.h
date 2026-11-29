// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
class LLRenderTarget;
namespace LLSnowPastelTracking
{
bool enabled();
void setEnabled(bool on);
// World image only, after the effect chain and before HUD/UI.
void render(LLRenderTarget& world);
}
