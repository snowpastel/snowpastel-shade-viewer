// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include <string>
class LLRenderTarget;
namespace LLSnowPastelFull
{
bool enabled();
bool apply(LLRenderTarget*& source, LLRenderTarget*& destination);
void present();
void showOverlay();
void shutdown();
void endCapture();
int explorerState();
std::string explorerPath(int field, int index = 0);
bool isPreset(const std::string& path);
bool explorerCommand(int command, const std::string& path = {}, bool on = false);
extern bool capturing;
extern bool captureFailed;
}
