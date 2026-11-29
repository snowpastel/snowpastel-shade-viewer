// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
class LLRenderTarget;
namespace LLSnowPastelFull
{
bool enabled();
bool apply(LLRenderTarget*& source, LLRenderTarget*& destination);
void present();
void showOverlay();
void shutdown();
extern bool capturing;
extern bool captureFailed;
}
