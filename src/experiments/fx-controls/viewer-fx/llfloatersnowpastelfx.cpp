// SnowPastel FX controls. SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llfloatersnowpastelfx.h"
#include "snowpastelfxstate.h"
#include "llviewercontrol.h"
#include "llcombobox.h"
#include "llsliderctrl.h"
#include "lltextbox.h"
#include "lllineeditor.h"
#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llfloaterreg.h"
#include "llfloatersnapshot.h"
#include "llsnapshotlivepreview.h"
#include "llviewermenufile.h"
#include "llcallbacklist.h"
#include "lldir.h"
#include <cmath>

namespace
{
bool sSnapshotUpdateQueued = false;
void refreshFXSnapshot()
{
    auto* snapshot = LLFloaterSnapshot::findInstance();
    if (!snapshot || !snapshot->getVisible()) return;
    if (snapshot->isWaitingState())
    {
        // Keep one pending update even if the FX panel is hidden/destroyed.
        if (!sSnapshotUpdateQueued)
        {
            sSnapshotUpdateQueued = true;
            doOnIdleRepeating([]() {
                auto* current = LLFloaterSnapshot::findInstance();
                if (current && current->getVisible() && current->isWaitingState()) return false;
                sSnapshotUpdateQueued = false;
                refreshFXSnapshot();
                return true;
            });
        }
        return;
    }
    if (auto* preview = snapshot->getPreviewView())
    {
        // Invalidate immediately and debounce rendering while the slider moves,
        // including when automatic snapshot refresh is disabled.
        preview->updateSnapshot(true, true, 0.35f);
        snapshot->impl->updateControls(snapshot);
    }
}
}

LLFloaterSnowPastelFX::LLFloaterSnowPastelFX(const LLSD& key) : LLFloater(key) {}

std::string LLFloaterSnowPastelFX::presetFile(const std::string& name)
{
    return gDirUtilp->getExpandedFilename(LL_PATH_APP_SETTINGS, "shade_fx", name);
}

bool LLFloaterSnowPastelFX::postBuild()
{
    mEffects = getChild<LLComboBox>("effect");
    mStrength = getChild<LLSliderCtrl>("strength");
    mStatus = getChild<LLTextBox>("status");
    mPath = getChild<LLLineEditor>("path");
    mPath->setEnabled(false);
    getChild<LLCheckBoxCtrl>("enabled")->setCommitCallback([this](LLUICtrl*, const LLSD&) { changed(); });
    mEffects->setCommitCallback([this](LLUICtrl*, const LLSD&) {
        const std::string choice = mEffects->getValue().asString();
        if (choice == "sepia") selectFile(presetFile("Sepia.fx"));
        else if (choice == "mono") selectFile(presetFile("SnowPastelReShadeMonochrome.fx"));
    });
    getChild<LLButton>("open")->setCommitCallback([this](LLUICtrl*, const LLSD&) { openFile(); });
    mStrength->setCommitCallback([this](LLUICtrl*, const LLSD&) {
        const F32 value = mStrength->getValueF32();
        if (!std::isfinite(value)) return;
        gSavedSettings.setF32("SnowPastelFXStrength", llclamp(value, 0.f, 1.f));
        gSavedSettings.setBOOL("SnowPastelFXOverrideStrength", true);
        changed();
    });
    getChild<LLButton>("defaults")->setCommitCallback([this](LLUICtrl*, const LLSD&) {
        gSavedSettings.setBOOL("SnowPastelFXOverrideStrength", false);
        F32 value = 0.f;
        if (snowpastelFXStrengthDefault(gSavedSettings.getString("SnowPastelFXFile"), value))
            mStrength->setValue(value);
        changed();
    });
    getChild<LLButton>("reload")->setCommitCallback([this](LLUICtrl*, const LLSD&) {
        gSavedSettings.setU32("SnowPastelFXReload", gSavedSettings.getU32("SnowPastelFXReload") + 1);
        changed();
    });
    getChild<LLButton>("snapshot")->setCommitCallback([](LLUICtrl*, const LLSD&) {
        LLFloaterReg::showInstance("snapshot");
    });
    refreshControls();
    return true;
}

void LLFloaterSnowPastelFX::selectFile(const std::string& file)
{
    if (file.empty()) return;
    gSavedSettings.setBOOL("SnowPastelFXReShadeMode", true);
    gSavedSettings.setString("SnowPastelFXFile", file);
    gSavedSettings.setBOOL("SnowPastelFXOverrideStrength", false);
    gSavedSettings.setU32("SnowPastelFXReload", gSavedSettings.getU32("SnowPastelFXReload") + 1);
    changed();
}

void LLFloaterSnowPastelFX::openFile()
{
    // Picker callback can arrive after the floater was destroyed.
    const LLHandle<LLFloater> handle = getHandle();
    LLFilePickerReplyThread::startPicker(
        [handle](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter) {
            if (files.empty() || handle.isDead()) return;
            auto* floater = static_cast<LLFloaterSnowPastelFX*>(handle.get());
            floater->selectFile(files.front());
        }, LLFilePicker::FFLOAD_ALL, false);
}

void LLFloaterSnowPastelFX::changed()
{
    refreshFXSnapshot();
    refreshControls();
}

void LLFloaterSnowPastelFX::refreshControls()
{
    std::string file = gSavedSettings.getString("SnowPastelFXFile");
    if (file.empty()) file = presetFile("SnowPastelMonochrome.fx");
    if (mListedFile != file)
    {
        mEffects->clearRows();
        mEffects->add(getString("sepia"), LLSD("sepia"));
        mEffects->add(getString("mono"), LLSD("mono"));
        if (file == presetFile("Sepia.fx")) mEffects->setValue("sepia");
        else if (file == presetFile("SnowPastelReShadeMonochrome.fx")) mEffects->setValue("mono");
        else
        {
            mEffects->add(gDirUtilp->getBaseFileName(file), LLSD("custom"));
            mEffects->setValue("custom");
        }
        mPath->setValue(file);
        mPath->setToolTip(file);
        mListedFile = file;
    }
    F32 default_strength = 0.f;
    const bool enabled = gSavedSettings.getBOOL("SnowPastelFXEnabled");
    const bool ready = snowpastelFXReady(file);
    const bool has_strength = snowpastelFXStrengthDefault(file, default_strength);
    mStrength->setEnabled(has_strength);
    getChild<LLButton>("defaults")->setEnabled(has_strength);
    const bool overridden = gSavedSettings.getBOOL("SnowPastelFXOverrideStrength");
    if (has_strength && !mStrength->hasFocus())
        mStrength->setValue(overridden ? gSavedSettings.getF32("SnowPastelFXStrength") : default_strength);
    getChild<LLTextBox>("strength_mode")->setValue(getString(has_strength ?
        (overridden ? "adjusted" : "fx_default") : "strength_unavailable"));
    const std::string detail = gSavedSettings.getString("SnowPastelFXStatus");
    const std::string status = getString(!enabled ? "off" : ready ? "loaded" :
        detail.rfind("FX unavailable", 0) == 0 ? "failed" : "pending");
    if (status != mStatusText)
    {
        mStatus->setValue(status);
        mStatusText = status;
    }
    mStatus->setToolTip(detail);
}

void LLFloaterSnowPastelFX::draw()
{
    refreshControls();
    LLFloater::draw();
}
