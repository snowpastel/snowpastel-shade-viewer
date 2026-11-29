// SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llfloaterfxexplorer.h"
#include "llsnowpastelfull.h"
#include "llsnowpasteltracking.h"
#include "llbutton.h"
#include "llcheckboxctrl.h"
#include "llcombobox.h"
#include "llfiltereditor.h"
#include "llstring.h"
#include "llscrolllistctrl.h"
#include "llscrolllistitem.h"
#include "llgltffoldermodel.h"
#include "llfolderview.h"
#include "llpanel.h"
#include "llrender2dutils.h"
#include "llmenugl.h"
#include "llviewermenu.h"
#include "lluictrlfactory.h"
#include "lldir.h"
#include "llsdserialize.h"
#include "llsdutil.h"
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace fs=std::filesystem;
namespace {
fs::path path8(const std::string& text)
{
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(text.data()),text.size()));
}
std::string text8(const fs::path& path)
{
    const auto text=path.u8string();return {reinterpret_cast<const char*>(text.data()),text.size()};
}
std::vector<fs::directory_entry> entries(const std::string& path)
{
    std::error_code ec;std::vector<fs::directory_entry> out;
    for (fs::directory_iterator it(path8(path),fs::directory_options::skip_permission_denied,ec),end;
         !ec && it!=end && out.size()<4096;it.increment(ec)) {
        if (!it->is_symlink(ec)) out.push_back(*it);
    }
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.path().filename()<b.path().filename();});
    return out;
}
bool under(const std::string& path,const std::string& root)
{
    const auto rel=path8(path).lexically_relative(path8(root));
    return !rel.empty() && *rel.begin()!=L"..";
}
void row(LLScrollListCtrl* list,const std::string& key,const std::string& label,const std::string& icon,const std::string& tip)
{
    LLSD r;r["value"]=key;
    r["columns"][0]["column"]="icon";r["columns"][0]["type"]="icon";r["columns"][0]["value"]=icon;
    r["columns"][1]["column"]="name";r["columns"][1]["value"]=label;r["columns"][1]["tool_tip"]=tip;
    list->addElement(r);
}
// Reuse the Viewer readonly tree model (no inventory mutation operations).
// The native folder view owns indentation, disclosure arrows, icons and keys.
class PresetFolderItem final : public LLGLTFFolderItem
{
public:
    PresetFolderItem(const std::string& path,const std::string& label,LLFolderViewModelInterface& model)
        :LLGLTFFolderItem(model),mPath(path),mLabel(label),mDisplayLabel(label){}
    const std::string& getName() const override {return mLabel;}
    const std::string& getDisplayName() const override {return mDisplayLabel;}
    const std::string& getSearchableName() const override {return mLabel;}
    LLPointer<LLUIImage> getIcon() const override
    {
        return LLUI::getUIImage(mPath == "@favorites" ? "Favorite_Star_Active" : "Inv_FolderClosed");
    }
    LLPointer<LLUIImage> getIconOpen() const override
    {
        return mPath == "@favorites" ? getIcon() : LLUI::getUIImage("Inv_FolderOpen");
    }
    const std::string mPath,mLabel;
    std::string mDisplayLabel;
};
class PresetFolderModel final : public LLGLTFViewModel
{
public:
    void sort(LLFolderViewFolder* folder) override
    {
        const bool pin_favorites = folder == mFolderView && needsSort(folder->getViewModelItem());
        LLGLTFViewModel::sort(folder);
        if (pin_favorites) {
            // sortFolders is stable. Keep the native order of all other folders.
            folder->sortFolders([](const LLFolderViewFolder* a, const LLFolderViewFolder* b) {
                const auto* left = static_cast<const PresetFolderItem*>(a->getViewModelItem());
                const auto* right = static_cast<const PresetFolderItem*>(b->getViewModelItem());
                return left->mPath == "@favorites" && right->mPath != "@favorites";
            });
        }
    }
};
class PresetFolderView final : public LLFolderView
{
public:
    explicit PresetFolderView(const Params& p):LLFolderView(p){}
    bool handleRightMouseDown(S32,S32,MASK) override {return true;}
};
class FavoritesFolder final : public LLFolderViewFolder
{
public:
    explicit FavoritesFolder(const Params& p) : LLFolderViewFolder(p) {}

    void draw() override
    {
        LLFolderViewFolder::draw();
        static const LLUIColor separator = LLUIColorTable::instance().getColor("MenuItemDisabledColor");
        gl_rect_2d(4, 1, getRect().getWidth() - 4, 0, separator.get());
    }
};
}
LLFloaterFXExplorer::LLFloaterFXExplorer(const LLSD& key):LLFloater(key)
{
    mCommitCallbackRegistrar.add("FXExplorer.Favorite",boost::bind(&LLFloaterFXExplorer::toggleFavorite,this));
}
LLFloaterFXExplorer::~LLFloaterFXExplorer()
{
    if (auto* menu=mPopup.get()) menu->die();
    // Views release their model listeners before the model member is destroyed.
    if(mFolderScroller){mFolderPanel->removeChild(mFolderScroller);delete mFolderScroller;}
}
bool LLFloaterFXExplorer::postBuild()
{
    mPreset=getChild<LLComboBox>("preset");mEnabled=getChild<LLCheckBoxCtrl>("enabled");
    mFolderPanel=getChild<LLPanel>("folders");mItems=getChild<LLScrollListCtrl>("items");
    auto* tracking = getChild<LLCheckBoxCtrl>("head_tracking");
    tracking->set(LLSnowPastelTracking::enabled());
    tracking->setCommitCallback([tracking](LLUICtrl*, const LLSD&) {
        LLSnowPastelTracking::setEnabled(tracking->get());
    });
    initFolders();
    getChild<LLFilterEditor>("filter")->setCommitCallback([this](LLUICtrl* editor, const LLSD&) {
        std::string query = editor->getValue().asString();
        LLStringUtil::trim(query);
        query = utf8str_tolower(query);
        if (query != mFilter) {
            mFilter = query;
            mItems->setScrollPos(0);
            rebuildItems();
        }
    });
    getChild<LLButton>("previous")->setCommitCallback([this](LLUICtrl*,const LLSD&){stepPreset(true);});
    getChild<LLButton>("next")->setCommitCallback([this](LLUICtrl*,const LLSD&){stepPreset(false);});
    mPreset->setCommitCallback([this](LLUICtrl*,const LLSD&){choosePreset();});
    mEnabled->setCommitCallback([this](LLUICtrl*,const LLSD&){if(!mSync)LLSnowPastelFull::explorerCommand(4,{},mEnabled->get());});
    mItems->setCommitCallback([this](LLUICtrl*,const LLSD&){chooseItem();});
    mItems->setRightMouseDownCallback(boost::bind(&LLFloaterFXExplorer::rightClick,this,_1,_2,_3));
    auto* menu=LLUICtrlFactory::getInstance()->createFromFile<LLContextMenu>("menu_fx_explorer.xml",gMenuHolder,LLViewerMenuHolderGL::child_registry_t::instance());
    if(menu)mPopup=menu->getHandle();
    loadFavorites();return true;
}
void LLFloaterFXExplorer::onOpen(const LLSD&) { refresh(true); }
void LLFloaterFXExplorer::draw() { refresh(false);mFolders->update();LLFloater::draw(); }
void LLFloaterFXExplorer::refresh(bool force)
{
    const int state=LLSnowPastelFull::explorerState();const bool ready=(state&1) && !(state&10);
    mEnabled->setEnabled(ready);
    // setEnabled(false) on LLScrollListCtrl also clears every selected row.
    mItems->setCanSelect(ready);
    mSync=true;mEnabled->set((state&4)!=0);mSync=false;
    const bool completed = mPresetPending && ready;
    if (completed || !(state&1)) mPresetPending = false;
    if(!(state&1)){
        getChild<LLButton>("previous")->setEnabled(false);
        getChild<LLButton>("next")->setEnabled(false);
        mPreset->setEnabled(false);
        mItems->setCommentText(getString("waiting"));return;
    }
    const auto current=text8(path8(LLSnowPastelFull::explorerPath(0)).lexically_normal().make_preferred());
    const bool changed=current!=mCurrent;
    if(changed)mCurrent=current;
    if(force || changed || mRefreshTimer.getElapsedTimeF32()>3.0f) {
        mRefreshTimer.reset();
        const auto addroot=[this](const std::string& path){
            std::error_code ec;if(path.empty() || !fs::is_directory(path8(path),ec))return;
            mRoots.insert(path);
        };
        addroot(LLSnowPastelFull::explorerPath(1));
        bool contained=false;
        for(const auto& root:mRoots) if(under(current,root))contained=true;
        if(!contained)addroot(text8(path8(current).parent_path()));
        const bool library_changed = rebuildFolders();
        const bool choose_top = !mFolderViews.count(mFolder);
        std::string previous_folder = mFolder;
        if (choose_top || (changed && !completed && !mPresetPending && mFolder != "@favorites")) {
            const auto listed = mFolderPresets.find(mFolder);
            if (listed == mFolderPresets.end() ||
                std::find(listed->second.begin(), listed->second.end(), current) == listed->second.end()) {
                mFolder = text8(path8(current).parent_path());
                if (choose_top) {
                    auto parent = mFolderParents.find(mFolder);
                    while (parent != mFolderParents.end() && !parent->second.empty()) {
                        mFolder = parent->second;
                        parent = mFolderParents.find(mFolder);
                    }
                }
            }
        }
        if (mFolders->getSelectedItems().empty() || previous_folder != mFolder) revealFolder();
        if (force || library_changed || previous_folder != mFolder) {
            rebuildItems();
        }
    }
    if (changed || completed) syncSelection(true);
    const bool can_step = ready && !mVisiblePaths.empty() &&
        (mVisiblePaths.size() > 1 || mVisiblePaths.front() != mCurrent);
    getChild<LLButton>("previous")->setEnabled(can_step);
    getChild<LLButton>("next")->setEnabled(can_step);
    mPreset->setEnabled(ready && !mVisiblePaths.empty());
}
void LLFloaterFXExplorer::initFolders()
{
    mFolderModel=std::make_unique<PresetFolderModel>();
    LLScrollContainer::Params sc(LLUICtrlFactory::getDefaultParams<LLFolderViewScrollContainer>());
    sc.name="folder_scroller";sc.rect=LLRect(0,mFolderPanel->getRect().getHeight(),mFolderPanel->getRect().getWidth(),0);
    mFolderScroller=LLUICtrlFactory::create<LLFolderViewScrollContainer>(sc);
    mFolderScroller->setFollowsAll();mFolderPanel->addChild(mFolderScroller);
    LLFolderView::Params p(LLUICtrlFactory::getDefaultParams<LLFolderView>());
    p.name="preset_folders";p.title="";p.rect=LLRect(0,0,mFolderPanel->getRect().getWidth(),0);
    p.parent_panel=mFolderPanel;p.listener=new PresetFolderItem("","",*mFolderModel);
    p.font_color=LLUIColorTable::instance().getColor("MenuItemEnabledColor");
    p.font_highlight_color=LLUIColorTable::instance().getColor("MenuItemEnabledColor");
    p.view_model=mFolderModel.get();p.root=nullptr;p.use_ellipses=true;
    p.allow_multiselect=false;p.allow_drag=false;p.suppress_folder_menu=true;p.options_menu="";
    mFolders=LLUICtrlFactory::create<PresetFolderView>(p);
    mFolderScroller->addChild(mFolders);mFolders->setScrollContainer(mFolderScroller);mFolders->setFollowsAll();mFolders->setOpen(true);
    // The second argument controls keyboard focus. Collapsing an ancestor can
    // also select a new visible row without requesting focus.
    mFolders->setSelectCallback([this](const std::deque<LLFolderViewItem*>&,bool){chooseFolder();});
}
bool LLFloaterFXExplorer::rebuildFolders()
{
    const std::string library = LLSnowPastelFull::explorerPath(1);
    std::map<std::string,std::string> parents;
    std::map<std::string,std::vector<std::string>> presets;
    parents["@favorites"] = "";
    auto& favorites = presets["@favorites"];
    for (const auto& path : mFavorites) {
        if (LLSnowPastelFull::isPreset(path)) favorites.push_back(path);
    }

    // Existing collections predate the per-author source marker.
    static const std::set<std::string> distributed{"AquitaineStudio", "Okami", "WiFi", "Witch", "ipsuShade"};
    std::function<void(const std::string&,const std::string&,int)> scan =
        [&](const std::string& path, const std::string& parent, int depth)
    {
        if (depth > 12 || parents.size() >= 2048) return;
        std::vector<std::string> contents;
        const bool library_root = path == library;
        for (const auto& entry : entries(path)) {
            std::error_code ec;
            const std::string child = text8(entry.path());
            if (entry.is_directory(ec)) {
                std::string child_parent = path;
                if (library_root) {
                    const bool author_collection = distributed.count(text8(entry.path().filename())) ||
                        fs::is_regular_file(entry.path() / ".distributed-source", ec);
                    child_parent = author_collection ? "@distributed" : "";
                }
                scan(child, child_parent, depth + 1);
                const auto found = presets.find(child);
                if (found == presets.end()) continue;
                if (!library_root || child_parent == "@distributed") {
                    auto& target = library_root ? presets["@distributed"] : contents;
                    target.insert(target.end(), found->second.begin(), found->second.end());
                }
            } else if (entry.is_regular_file(ec) && LLSnowPastelFull::isPreset(child)) {
                contents.push_back(child);
            }
        }
        if (!contents.empty()) {
            parents[path] = parent;
            presets[path] = std::move(contents);
        }
    };
    for (const auto& root : mRoots) scan(root, "", 0);
    if (presets.count("@distributed")) parents["@distributed"] = "";
    const bool contents_changed = presets != mFolderPresets;
    if (contents_changed) mFolderPresets = std::move(presets);
    const auto update_label = [this](PresetFolderItem& item) {
        const auto count = mFolderPresets.at(item.mPath).size();
        item.mDisplayLabel = getString("folder_count", {{"[NAME]",item.mLabel},{"[COUNT]",std::to_string(count)}});
        if (item.mPath == "@distributed") return item.mDisplayLabel;
        return item.mDisplayLabel + "\n" + (item.mPath == "@favorites" ? getString("favorites_tip") : item.mPath);
    };
    if (parents == mFolderParents) {
        if (contents_changed) {
            for (const auto& [path, view] : mFolderViews) {
                auto& item = static_cast<PresetFolderItem&>(*view->getViewModelItem());
                view->setToolTip(update_label(item));
                view->refresh();
            }
            mFolders->requestArrange();
        }
        return contents_changed;
    }

    std::set<std::string> opened;
    for (const auto& [path, view] : mFolderViews) {
        if (view->isOpen()) opened.insert(path);
    }
    mSync = true;
    mFolders->clearSelection();
    while (mFolders->getFoldersBegin() != mFolders->getFoldersEnd())
        (*mFolders->getFoldersBegin())->destroyView();
    while (mFolders->getItemsBegin() != mFolders->getItemsEnd())
        (*mFolders->getItemsBegin())->destroyView();
    mFolderViews.clear();
    mFolderParents = std::move(parents);
    std::map<std::string,std::vector<std::string>> children;
    for (const auto& [path, parent] : mFolderParents) children[parent].push_back(path);

    std::function<void(const std::string&,LLFolderViewFolder*)> add =
        [&](const std::string& path, LLFolderViewFolder* parent)
    {
        std::string label = text8(path8(path).filename());
        if (path == "@favorites") label = getString("favorites");
        else if (path == "@distributed") label = getString("distributed");
        else if (path == library) label = getString("library_files");
        LLFolderViewItem::Params p(LLUICtrlFactory::getDefaultParams<LLFolderViewItem>());
        p.name = path;
        p.root = mFolders;
        auto* item_model = new PresetFolderItem(path, label, *mFolderModel);
        p.tool_tip = update_label(*item_model);
        p.listener = item_model;
        p.font_color = LLUIColorTable::instance().getColor("MenuItemEnabledColor");
        p.font_highlight_color = LLUIColorTable::instance().getColor("MenuItemEnabledColor");
        const auto descendants = children.find(path);
        // SL lays out folders before leaves, even when a leaf's sort key is first.
        if (descendants == children.end() && path != "@favorites") {
            auto* item = LLUICtrlFactory::create<LLFolderViewItem>(p);
            item->addToFolder(parent);
            mFolderViews[path] = item;
        } else {
            auto* folder = path == "@favorites" ? LLUICtrlFactory::create<FavoritesFolder>(p)
                                                : LLUICtrlFactory::create<LLFolderViewFolder>(p);
            folder->addToFolder(parent);
            mFolderViews[path] = folder;
            if (descendants != children.end()) {
                for (const auto& child : descendants->second) add(child, folder);
            }
            folder->setChildrenInited(true);
            folder->setOpen(opened.count(path) != 0);
        }
    };
    for (const auto& path : children[""]) add(path, mFolders);
    mFolders->setChildrenInited(true);
    mFolders->requestArrange();
    mSync = false;
    return true;
}
void LLFloaterFXExplorer::revealFolder()
{
    const auto it=mFolderViews.find(mFolder);if(it==mFolderViews.end())return;
    mSync=true;
    for(auto* parent=it->second->getParentFolder();parent && parent!=mFolders;parent=parent->getParentFolder())parent->setOpen(true);
    mFolders->setSelection(it->second,false);mSync=false;
}
void LLFloaterFXExplorer::rebuildItems()
{
    mSync=true;const int scroll=mItems->getScrollPos();mItems->deleteAllItems();
    mPreset->removeall();
    mVisiblePaths.clear();
    const auto found = mFolderPresets.find(mFolder);
    if (found != mFolderPresets.end()) {
        for (const auto& path : found->second) {
            const auto name = text8(path8(path).filename());
            if (!mFilter.empty() && utf8str_tolower(name).find(mFilter) == std::string::npos) continue;
            mVisiblePaths.push_back(path);
            row(mItems,path,name,mFavorites.count(path) ? "Favorite_Star_Active" : "Inv_Notecard",path);
            mPreset->add(name,path);
        }
    }
    mItems->setCommentText(getString(mFilter.empty() ? "empty" : "no_matches"));
    mItems->setScrollPos(scroll);mSync=false;
    syncSelection(true);
}
void LLFloaterFXExplorer::syncSelection(bool scroll_to_current)
{
    mSync = true;
    const bool listed = mItems->setSelectedByValue(mCurrent,true);
    mPreset->setValue(mCurrent);
    if (!listed) mPreset->setLabel(text8(path8(mCurrent).filename()));
    if (listed && scroll_to_current) mItems->scrollToShowSelected();
    mPreset->setToolTip(mCurrent);
    mSync = false;
}
void LLFloaterFXExplorer::requestPreset(const std::string& path)
{
    if (mSync || path.empty() || path == mCurrent) return;
    if (!mPresetPending && (LLSnowPastelFull::explorerState() & 11) == 1)
        mPresetPending = LLSnowPastelFull::explorerCommand(1,path);
    // Use the applied path for the highlight until ReShade confirms the change.
    syncSelection(false);
}
void LLFloaterFXExplorer::stepPreset(bool previous)
{
    if (mVisiblePaths.empty()) return;
    auto it = std::find(mVisiblePaths.begin(), mVisiblePaths.end(), mCurrent);
    if (previous) {
        if (it == mVisiblePaths.begin()) it = mVisiblePaths.end();
        --it;
    } else if (it == mVisiblePaths.end() || ++it == mVisiblePaths.end()) {
        it = mVisiblePaths.begin();
    }
    requestPreset(*it);
}
void LLFloaterFXExplorer::chooseFolder()
{
    if(mSync || mFolders->getSelectedItems().empty())return;
    auto* item=dynamic_cast<PresetFolderItem*>(mFolders->getSelectedItems().front()->getViewModelItem());
    if(!item || item->mPath.empty() || item->mPath==mFolder)return;
    mFolder=item->mPath;
    mItems->setScrollPos(0);
    rebuildItems();
}
void LLFloaterFXExplorer::chooseItem()
{
    if(mSync)return;
    const auto path=mItems->getSelectedValue().asString();
    requestPreset(path);
}
void LLFloaterFXExplorer::choosePreset()
{
    if(!mSync)requestPreset(mPreset->getValue().asString());
}
void LLFloaterFXExplorer::rightClick(LLUICtrl* ctrl,S32 x,S32 y)
{
    auto* item=mItems->hitItem(x,y);auto* menu=dynamic_cast<LLContextMenu*>(mPopup.get());
    if(!item || !menu)return;mContextPath=item->getValue().asString();
    menu->getChild<LLUICtrl>("favorite")->setValue(getString(mFavorites.count(mContextPath)?"unfavorite":"favorite"));
    menu->buildDrawLabels();menu->updateParent(LLMenuGL::sMenuContainer);menu->show(x,y);LLMenuGL::showPopup(ctrl,menu,x,y);
}
void LLFloaterFXExplorer::toggleFavorite()
{
    if(mContextPath.empty())return;
    if(!mFavorites.erase(mContextPath))mFavorites.insert(mContextPath);
    saveFavorites();
    const S32 scroll = mItems->getScrollPos();
    refresh(true);
    mItems->setScrollPos(scroll);
}
void LLFloaterFXExplorer::loadFavorites()
{
    std::ifstream file(path8(gDirUtilp->getExpandedFilename(LL_PATH_USER_SETTINGS,"fx_explorer_favorites.xml")));
    LLSD data;if(file && LLSDSerialize::fromXMLDocument(data,file)>0 && data.isArray())
        for(const auto& value: llsd::inArray(data))if(value.isString())mFavorites.insert(value.asString());
}
void LLFloaterFXExplorer::saveFavorites()
{
    LLSD data=LLSD::emptyArray();for(const auto& path:mFavorites)data.append(path);
    std::ofstream file(path8(gDirUtilp->getExpandedFilename(LL_PATH_USER_SETTINGS,"fx_explorer_favorites.xml")));
    if(file)LLSDSerialize::toPrettyXML(data,file);
}
