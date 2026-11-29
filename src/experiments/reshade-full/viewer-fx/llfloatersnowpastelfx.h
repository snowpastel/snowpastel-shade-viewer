// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include "llfloater.h"
// Retains the existing menu registration but opens ReShade's real overlay.
class LLFloaterSnowPastelFX : public LLFloater
{
public:
    explicit LLFloaterSnowPastelFX(const LLSD& key) : LLFloater(key) {}
    bool postBuild() override { return true; }
    void onOpen(const LLSD&) override;
};
