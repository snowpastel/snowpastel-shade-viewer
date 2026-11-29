// SnowPastel FX controls. SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include "llfloater.h"
#include <string>

class LLComboBox;
class LLSliderCtrl;
class LLTextBox;
class LLLineEditor;

class LLFloaterSnowPastelFX : public LLFloater
{
public:
    explicit LLFloaterSnowPastelFX(const LLSD& key);
    bool postBuild() override;
    void draw() override;
private:
    void selectFile(const std::string& file);
    void openFile();
    void refreshControls();
    void changed();
    static std::string presetFile(const std::string& name);
    LLComboBox* mEffects = nullptr;
    LLSliderCtrl* mStrength = nullptr;
    LLTextBox* mStatus = nullptr;
    LLLineEditor* mPath = nullptr;
    std::string mListedFile;
    std::string mStatusText;
};
