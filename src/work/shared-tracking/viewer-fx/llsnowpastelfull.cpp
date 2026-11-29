// SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llsnowpastelfull.h"
#include "llsnowpasteltracking.h"
#include "llappviewer.h"
#include "llmodaldialog.h"
#include "llstartup.h"
#include "lltoast.h"
#include "llrendertarget.h"
#include "llglslshader.h"
#include "llfloatersnapshot.h"
#include "llsnapshotlivepreview.h"
#include "pipeline.h"
#include <Windows.h>
#include <utility>
#include <vector>

namespace LLSnowPastelFull
{
bool capturing = false;
bool captureFailed = false;
namespace
{
HMODULE module = nullptr;
using World = int(*)(unsigned, unsigned, unsigned, unsigned, unsigned, float, float, int);
using Present = int(*)();
using Action = void(*)();
using Revision = unsigned long long(*)();
using TrackingTargets = int(*)(const float*, const float*, int);
TrackingTargets setTrackingTargets = nullptr;
World renderWorld = nullptr;
Present renderOverlay = nullptr;
Action openOverlay = nullptr, hideOverlay = nullptr, destroy = nullptr, endShot = nullptr;
Revision revision = nullptr;
using ExplorerState = int(*)();
using ExplorerPath = int(*)(int,int,char*,unsigned);
using ExplorerIsPreset = int(*)(const char*);
using ExplorerCommand = int(*)(int,const char*,int);
ExplorerState getExplorerState = nullptr;
ExplorerPath getExplorerPath = nullptr;
ExplorerIsPreset checkExplorerPreset = nullptr;
ExplorerCommand sendExplorerCommand = nullptr;
bool inWorld()
{
    auto* app = LLAppViewer::instance();
    return app && LLStartUp::getStartupState() == STATE_STARTED &&
        !app->quitRequested() && !app->logoutRequestSent() && !LLApp::isExiting() &&
        !gDoDisconnect && !gDisconnected;
}
bool overlayAllowed()
{
    return inWorld() && LLModalDialog::activeCount() == 0 &&
        !LLNotificationsUI::LLToast::isAlertToastShown();
}
bool load()
{
    if (module) return renderWorld && renderOverlay && hideOverlay && setTrackingTargets;
    wchar_t path[4096] = {};
    const DWORD size = GetEnvironmentVariableW(L"SNOWPASTEL_FULL_RESHADE_DLL", path, 4096);
    if (!size || size >= 4096) return false;
    module = LoadLibraryW(path);
    if (!module) { LL_WARNS("SnowPastelFull") << "Full ReShade DLL load failed: " << GetLastError() << LL_ENDL; return false; }
    setTrackingTargets = reinterpret_cast<TrackingTargets>(GetProcAddress(module, "SnowPastelViewerTrackingTargetsV1"));
    renderWorld = reinterpret_cast<World>(GetProcAddress(module, "SnowPastelViewerWorldDepth"));
    renderOverlay = reinterpret_cast<Present>(GetProcAddress(module, "SnowPastelReShadePresent"));
    openOverlay = reinterpret_cast<Action>(GetProcAddress(module, "SnowPastelReShadeShowOverlay"));
    hideOverlay = reinterpret_cast<Action>(GetProcAddress(module, "SnowPastelReShadeHideOverlay"));
    destroy = reinterpret_cast<Action>(GetProcAddress(module, "SnowPastelReShadeShutdown"));
    endShot = reinterpret_cast<Action>(GetProcAddress(module, "SnowPastelViewerEndCapture"));
    revision = reinterpret_cast<Revision>(GetProcAddress(module, "SnowPastelReShadeRevision"));
    getExplorerState = reinterpret_cast<ExplorerState>(GetProcAddress(module, "SnowPastelExplorerState"));
    getExplorerPath = reinterpret_cast<ExplorerPath>(GetProcAddress(module, "SnowPastelExplorerPath"));
    checkExplorerPreset = reinterpret_cast<ExplorerIsPreset>(GetProcAddress(module, "SnowPastelExplorerIsPreset"));
    sendExplorerCommand = reinterpret_cast<ExplorerCommand>(GetProcAddress(module, "SnowPastelExplorerCommand"));
    return renderWorld && renderOverlay && hideOverlay && setTrackingTargets;
}
}
bool enabled() { return GetEnvironmentVariableW(L"SNOWPASTEL_FULL_RESHADE_DLL", nullptr, 0) != 0; }
bool apply(LLRenderTarget*& source, LLRenderTarget*& destination)
{
    if (!inWorld()) return false;
    if (source->getUsage() != LLTexUnit::TT_TEXTURE || destination->getUsage() != LLTexUnit::TT_TEXTURE)
    {
        if (capturing) captureFailed = true;
        return false;
    }
    if (capturing && (gPipeline.mShadeCaptureUV.mV[2] < .999f || gPipeline.mShadeCaptureUV.mV[3] < .999f))
    {
        captureFailed = true;
        LL_WARNS("SnowPastelFull") << "Tiled full-runtime FX capture is not supported in this prototype" << LL_ENDL;
        return false;
    }
    if (!load()) { if (capturing) captureFailed = true; return false; }
    gGL.flush(); LLGLSLShader::unbind(); LLVertexBuffer::unbind();
    if (!gPipeline.mRT) { if (capturing) captureFailed = true; return false; }
    const auto& depth = gPipeline.mRT->deferredScreen;
    if (depth.getWidth() != source->getWidth() || depth.getHeight() != source->getHeight())
    { if (capturing) captureFailed = true; return false; }
    const auto projection = get_current_projection();
    float regions[68 * 4] = {}, info[68 * 4] = {};
    const int target_count = LLSnowPastelTracking::targets(regions, info);
    if (setTrackingTargets(regions, info, target_count) != 1)
    { if (capturing) captureFailed = true; return false; }
    const int result = renderWorld(source->getTexture(), destination->getTexture(), depth.getDepth(),
        source->getWidth(), source->getHeight(), projection[2][2], projection[3][2], capturing ? 1 : 0);
    if (result == 1) { std::swap(source, destination); return true; }
    static int previous = 999;
    if (result != previous) { LL_WARNS("SnowPastelFull") << "World FX readiness/result=" << result << LL_ENDL; previous = result; }
    if (capturing) captureFailed = true;
    return false;
}
void present()
{
    if (!overlayAllowed())
    {
        if (hideOverlay) hideOverlay();
        return;
    }
    if (!load()) return;
    gGL.flush(); LLGLSLShader::unbind(); LLVertexBuffer::unbind(); renderOverlay();
    static unsigned long long previous = 0;
    static bool pending = false;
    const auto current = revision ? revision() : 0;
    if (current && current != previous) { previous = current; pending = true; }
    if (pending)
    {
        auto *snapshot = LLFloaterSnapshot::findInstance();
        if (!snapshot || !snapshot->getVisible()) { pending = false; return; }
        if (!snapshot->isWaitingState())
        {
            if (auto *preview = snapshot->getPreviewView())
            {
                preview->updateSnapshot(true, true, .35f);
                snapshot->impl->updateControls(snapshot);
            }
            pending = false;
        }
    }
}
void showOverlay() { if (overlayAllowed() && load() && openOverlay) openOverlay(); }
void endCapture() { if (endShot) endShot(); }
void shutdown() { if (destroy) destroy(); }
int explorerState() { return inWorld() && load() && getExplorerState ? getExplorerState() : 0; }
std::string explorerPath(int field,int index)
{
    if (!getExplorerPath) return {};
    const int size=getExplorerPath(field,index,nullptr,0);
    if (size<=0 || size>65536) return {};
    std::vector<char> text(size);getExplorerPath(field,index,text.data(),unsigned(text.size()));return text.data();
}
bool isPreset(const std::string& path) { return checkExplorerPreset && checkExplorerPreset(path.c_str())==1; }
bool explorerCommand(int command,const std::string& path,bool on)
{
    return inWorld() && sendExplorerCommand && sendExplorerCommand(command,path.c_str(),on?1:0)==1;
}
}
