// SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llfloatersnowpastelfx.h"
#include "llsnowpastelfull.h"
void LLFloaterSnowPastelFX::onOpen(const LLSD&)
{
    closeFloater();
    LLSnowPastelFull::showOverlay();
}
