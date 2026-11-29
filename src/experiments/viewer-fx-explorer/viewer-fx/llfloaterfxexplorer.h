// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include "llfloater.h"
#include "lltimer.h"
#include <set>
#include <map>
#include <memory>
#include <string>
#include <vector>
class LLComboBox;
class LLCheckBoxCtrl;
class LLScrollListCtrl;
class LLGLTFViewModel;
class LLFolderView;
class LLFolderViewItem;
class LLFolderViewScrollContainer;
class LLPanel;
class LLFloaterFXExplorer : public LLFloater
{
public:
    explicit LLFloaterFXExplorer(const LLSD& key);
    ~LLFloaterFXExplorer() override;
    bool postBuild() override;
    void onOpen(const LLSD&) override;
    void draw() override;
private:
    void refresh(bool force);
    bool rebuildFolders();
    void initFolders();
    void revealFolder();
    void rebuildItems();
    void syncSelection(bool scroll_to_current);
    void stepPreset(bool previous);
    void requestPreset(const std::string& path);
    void chooseFolder();
    void chooseItem();
    void choosePreset();
    void rightClick(LLUICtrl*,S32 x,S32 y);
    void toggleFavorite();
    void loadFavorites();
    void saveFavorites();
    LLComboBox* mPreset=nullptr;
    LLCheckBoxCtrl* mEnabled=nullptr;
    LLPanel* mFolderPanel=nullptr;
    LLFolderView* mFolders=nullptr;
    LLFolderViewScrollContainer* mFolderScroller=nullptr;
    std::unique_ptr<LLGLTFViewModel> mFolderModel;
    std::map<std::string,LLFolderViewItem*> mFolderViews;
    std::map<std::string,std::string> mFolderParents;
    std::map<std::string,std::vector<std::string>> mFolderPresets;
    LLScrollListCtrl* mItems=nullptr;
    LLHandle<LLView> mPopup;
    std::set<std::string> mRoots;
    std::set<std::string> mFavorites;
    std::vector<std::string> mVisiblePaths;
    std::string mFilter;
    bool mPresetPending=false;
    std::string mCurrent,mFolder,mContextPath;
    bool mSync=false;
    LLTimer mRefreshTimer;
};
