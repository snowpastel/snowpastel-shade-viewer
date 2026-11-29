// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
namespace LLSnowPastelTracking
{
// Location service only: no effect, target-mode, frame or preset settings.
void update();
int targets(float* regions, float* info);
}
