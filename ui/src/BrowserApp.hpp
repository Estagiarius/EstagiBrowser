/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_UI_BROWSERAPP_HPP
#define ESTAGIBROWSER_UI_BROWSERAPP_HPP

#include "estagibrowser/core/ContentBlocker.hpp"
#include "estagibrowser/core/MemoryGovernor.hpp"
#include "estagibrowser/core/ShortcutController.hpp"
#include "estagibrowser/core/StorageManager.hpp"
#include "estagibrowser/core/TabManager.hpp"
#include "estagibrowser/core/UrlResolver.hpp"

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QEvent;
class QTimer;
class EngineSupervisor;
class ForeignViewportController;
class PlatformIntegration;

namespace bb { namespace cascades { class Application; } }

class BrowserApp : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString currentUrl READ currentUrl NOTIFY activeTabChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY activeTabChanged)
    Q_PROPERTY(QString currentHost READ currentHost NOTIFY activeTabChanged)
    Q_PROPERTY(int loadProgress READ loadProgress NOTIFY activeTabChanged)
    Q_PROPERTY(bool isLoading READ isLoading NOTIFY activeTabChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY activeTabChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY activeTabChanged)
    Q_PROPERTY(QString securityState READ securityState NOTIFY activeTabChanged)
    Q_PROPERTY(QString securityDetail READ securityDetail NOTIFY activeTabChanged)
    Q_PROPERTY(bool isPrivateTab READ isPrivateTab NOTIFY activeTabChanged)
    Q_PROPERTY(bool isDesktopMode READ isDesktopMode NOTIFY activeTabChanged)
    Q_PROPERTY(int zoomPercent READ zoomPercent NOTIFY activeTabChanged)
    Q_PROPERTY(bool isSpeedDial READ isSpeedDial NOTIFY activeTabChanged)
    Q_PROPERTY(bool currentBookmarked READ isCurrentBookmarked NOTIFY activeTabChanged)

    Q_PROPERTY(bool barsHidden READ barsHidden NOTIFY uiStateChanged)
    Q_PROPERTY(bool isFullscreen READ isFullscreen NOTIFY uiStateChanged)
    Q_PROPERTY(bool findBarVisible READ findBarVisible NOTIFY uiStateChanged)
    Q_PROPERTY(int findActiveMatch READ findActiveMatch NOTIFY uiStateChanged)
    Q_PROPERTY(int findTotalMatches READ findTotalMatches NOTIFY uiStateChanged)
    Q_PROPERTY(bool pageInputFocused READ pageInputFocused NOTIFY uiStateChanged)

    Q_PROPERTY(QString toastText READ toastText NOTIFY toastStateChanged)
    Q_PROPERTY(bool toastVisible READ toastVisible NOTIFY toastStateChanged)
    Q_PROPERTY(bool contextMenuVisible READ contextMenuVisible NOTIFY contextMenuChanged)
    Q_PROPERTY(QString contextLinkUrl READ contextLinkUrl NOTIFY contextMenuChanged)
    Q_PROPERTY(QString contextSelectionText READ contextSelectionText NOTIFY contextMenuChanged)

    Q_PROPERTY(bool engineCrashed READ engineCrashed NOTIFY engineStateChanged)
    Q_PROPERTY(QString engineMode READ engineMode NOTIFY engineStateChanged)
    Q_PROPERTY(QString gpuBackend READ gpuBackend NOTIFY engineStateChanged)
    Q_PROPERTY(QString crashMessage READ crashMessage NOTIFY engineStateChanged)

    Q_PROPERTY(int tabCount READ tabCount NOTIFY tabsChanged)
    Q_PROPERTY(int liveTabCount READ liveTabCount NOTIFY tabsChanged)
    Q_PROPERTY(int maxLiveTabs READ maxLiveTabs NOTIFY settingsChanged)
    Q_PROPERTY(int ramUsedMb READ ramUsedMb NOTIFY memoryChanged)
    Q_PROPERTY(int ramHardLimitMb READ ramHardLimitMb NOTIFY settingsChanged)

    Q_PROPERTY(bool adblockEnabled READ adblockEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int adblockBlockedCount READ adblockBlockedCount NOTIFY adblockCountChanged)
    Q_PROPERTY(QString searchEngineName READ searchEngineName NOTIFY settingsChanged)
    Q_PROPERTY(QString customSearchUrl READ customSearchUrl NOTIFY settingsChanged)
    Q_PROPERTY(bool defaultDesktopUa READ defaultDesktopUa NOTIFY settingsChanged)
    Q_PROPERTY(QString graphicsMode READ graphicsMode NOTIFY settingsChanged)
    Q_PROPERTY(bool retractBarsOnScroll READ retractBarsOnScroll NOTIFY settingsChanged)
    Q_PROPERTY(bool notifyDownloads READ notifyDownloads NOTIFY settingsChanged)

    Q_PROPERTY(bb::cascades::DataModel* tabsModel READ tabsModel CONSTANT)
    Q_PROPERTY(bb::cascades::DataModel* bookmarksModel READ bookmarksModel CONSTANT)
    Q_PROPERTY(bb::cascades::DataModel* foldersModel READ foldersModel CONSTANT)
    Q_PROPERTY(bb::cascades::DataModel* historyModel READ historyModel CONSTANT)
    Q_PROPERTY(bb::cascades::DataModel* downloadsModel READ downloadsModel CONSTANT)
    Q_PROPERTY(bb::cascades::DataModel* speedDialModel READ speedDialModel CONSTANT)
    Q_PROPERTY(bb::cascades::DataModel* adblockRulesModel READ adblockRulesModel CONSTANT)

public:
    explicit BrowserApp(bb::cascades::Application* app);
    virtual ~BrowserApp();

    // Property getters
    QString currentUrl() const;
    QString currentTitle() const;
    QString currentHost() const;
    int loadProgress() const;
    bool isLoading() const;
    bool canGoBack() const;
    bool canGoForward() const;
    QString securityState() const;
    QString securityDetail() const { return m_securityDetail; }
    bool isPrivateTab() const;
    bool isDesktopMode() const;
    int zoomPercent() const;
    bool isSpeedDial() const;
    bool isCurrentBookmarked() const;

    bool barsHidden() const { return m_barsHidden; }
    bool isFullscreen() const { return m_fullscreen; }
    bool findBarVisible() const { return m_findBarVisible; }
    int findActiveMatch() const { return m_findActiveMatch; }
    int findTotalMatches() const { return m_findTotalMatches; }
    bool pageInputFocused() const { return m_shortcuts.isPageInputFocused(); }

    QString toastText() const { return m_toastText; }
    bool toastVisible() const { return m_toastVisible; }
    bool contextMenuVisible() const { return m_contextMenuVisible; }
    QString contextLinkUrl() const { return m_contextLinkUrl; }
    QString contextSelectionText() const { return m_contextSelectionText; }

    bool engineCrashed() const;
    QString engineMode() const;
    QString gpuBackend() const;
    QString crashMessage() const;

    int tabCount() const { return static_cast<int>(m_tabs.totalTabsCount()); }
    int liveTabCount() const { return m_tabs.liveTabsCount(); }
    int maxLiveTabs() const { return m_ramGovernor.config().maxLiveTabs; }
    int ramUsedMb() const { return m_ramUsedMb; }
    int ramHardLimitMb() const { return m_ramGovernor.config().hardLimitMb; }

    bool adblockEnabled() const { return m_blocker.isEnabled(); }
    int adblockBlockedCount() const { return static_cast<int>(m_blocker.blockedCount()); }
    QString searchEngineName() const;
    QString customSearchUrl() const { return m_customSearchUrl; }
    bool defaultDesktopUa() const { return m_defaultDesktopUa; }
    QString graphicsMode() const { return m_graphicsMode; }
    bool retractBarsOnScroll() const { return m_retractBarsOnScroll; }
    bool notifyDownloads() const { return m_notifyDownloads; }

    bb::cascades::DataModel* tabsModel() { return m_tabsModel; }
    bb::cascades::DataModel* bookmarksModel() { return m_bookmarksModel; }
    bb::cascades::DataModel* foldersModel() { return m_foldersModel; }
    bb::cascades::DataModel* historyModel() { return m_historyModel; }
    bb::cascades::DataModel* downloadsModel() { return m_downloadsModel; }
    bb::cascades::DataModel* speedDialModel() { return m_speedDialModel; }
    bb::cascades::DataModel* adblockRulesModel() { return m_adblockRulesModel; }

    // QML invokable actions
    Q_INVOKABLE void navigateToInput(const QString& input);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void reload(bool bypassCache = false);
    Q_INVOKABLE void stopLoading();
    Q_INVOKABLE void goHomeSpeedDial();

    Q_INVOKABLE void createNewTab(bool isPrivate, const QString& url = "");
    Q_INVOKABLE void switchToTab(int tabId);
    Q_INVOKABLE void closeTab(int tabId);
    Q_INVOKABLE void discardTab(int tabId);

    Q_INVOKABLE void toggleDesktopMode();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void zoomReset();

    Q_INVOKABLE void openFindInPage();
    Q_INVOKABLE void findInPage(const QString& query, bool forward = true);
    Q_INVOKABLE void closeFindInPage();

    Q_INVOKABLE void toggleCurrentBookmark();
    Q_INVOKABLE void createBookmarkFolder(const QString& name);
    Q_INVOKABLE void selectBookmarkFolder(int folderId);
    Q_INVOKABLE void setBookmarkPinned(int bookmarkId, bool pinned);
    Q_INVOKABLE void deleteBookmark(int bookmarkId);

    Q_INVOKABLE void searchHistory(const QString& query);
    Q_INVOKABLE void deleteHistoryEntry(int id);
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void clearBrowsingData(bool cache, bool cookies, bool history, bool session);

    Q_INVOKABLE void pauseDownload(const QString& id);
    Q_INVOKABLE void resumeDownload(const QString& id);
    Q_INVOKABLE void cancelDownload(const QString& id);
    Q_INVOKABLE void openDownload(const QString& targetPath, const QString& mimeType);
    Q_INVOKABLE void shareDownload(const QString& targetPath, const QString& filename);
    Q_INVOKABLE void deleteDownloadEntry(const QString& id);

    Q_INVOKABLE void shareCurrentPage();
    Q_INVOKABLE void copyCurrentUrl();
    Q_INVOKABLE void pasteToPage();
    Q_INVOKABLE QString clipboardText() const;

    Q_INVOKABLE void dismissContextMenu();
    Q_INVOKABLE void openContextLinkInNewTab();
    Q_INVOKABLE void copyContextLink();
    Q_INVOKABLE void shareContextLink();

    Q_INVOKABLE void addCustomAdblockRule(const QString& pattern);
    Q_INVOKABLE void deleteCustomAdblockRule(int id);
    Q_INVOKABLE void setAdblockEnabled(bool enabled);

    Q_INVOKABLE void setRamHardLimitMb(int mb);
    Q_INVOKABLE void setMaxLiveTabs(int count);
    Q_INVOKABLE void setSearchEngine(const QString& engineName, const QString& customUrl = "");
    Q_INVOKABLE void setDefaultDesktopUa(bool desktop);
    Q_INVOKABLE void setGraphicsMode(const QString& mode);
    Q_INVOKABLE void setRetractBarsOnScroll(bool enabled);
    Q_INVOKABLE void setNotifyDownloads(bool enabled);

    Q_INVOKABLE void setUiInputFocused(bool focused);
    Q_INVOKABLE void setBarsHidden(bool hidden);
    Q_INVOKABLE void setSheetOpen(bool open);
    Q_INVOKABLE void exitFullscreen();
    Q_INVOKABLE void restartEngine();

signals:
    void activeTabChanged();
    void uiStateChanged();
    void toastStateChanged();
    void contextMenuChanged();
    void engineStateChanged();
    void tabsChanged();
    void memoryChanged();
    void settingsChanged();
    void adblockCountChanged();

    void focusAddressBarRequested();
    void openFindRequested();
    void openTabsRequested();
    void openBookmarksRequested();
    void openHistoryRequested();
    void openDownloadsRequested();
    void toastMessage(const QString& text);

protected:
    virtual bool eventFilter(QObject* watched, QEvent* event);

private slots:
    void onWindowGroupChanged(const QString& group);
    void onViewportSizeChanged(int width, int height);
    void onEngineReady(const QString& engineMode, const QString& gpuBackend, bool attached);
    void onEngineMessage(const QString& type, qint64 tabId, const QVariantMap& payload);
    void onEngineCrashed(const QString& reason);
    void onGpuFallbackTriggered();
    void onRssUpdated(qint64 uiRssKb, qint64 engineRssKb);
    void onExternalUrl(const QString& url);
    void onLifecycleStateChanged(const QString& state);
    void onMediaVolumeKey(int delta);
    void onHideToastTimeout();

private:
    void showToastInternal(const QString& text);
    void loadSettingsAndData();
    void loadAdblockRules();
    void syncAdblockToEngine();
    void ensureEngineStarted();
    void ensureEngineTabLive(estagibrowser::core::TabRecord* tab);
    void applyMemoryPolicy(qint64 uiRssKb, qint64 engineRssKb);
    void refreshTabsModel();
    void refreshBookmarksModels();
    void refreshHistoryModel(const QString& query = "");
    void refreshDownloadsModel();
    void refreshAdblockRulesModel();
    void persistSession();

    bb::cascades::Application* m_app;
    EngineSupervisor* m_supervisor;
    ForeignViewportController* m_viewport;
    PlatformIntegration* m_platform;
    QTimer* m_toastTimer;

    estagibrowser::core::StorageManager m_storage;
    estagibrowser::core::TabManager m_tabs;
    estagibrowser::core::MemoryGovernor m_ramGovernor;
    estagibrowser::core::ContentBlocker m_blocker;
    estagibrowser::core::ShortcutController m_shortcuts;
    estagibrowser::core::SearchEngine m_searchEngine;

    QString m_customSearchUrl;
    QString m_graphicsMode;
    QString m_securityDetail;
    QString m_toastText;
    QString m_contextLinkUrl;
    QString m_contextSelectionText;
    bool m_toastVisible;
    bool m_contextMenuVisible;
    bool m_defaultDesktopUa;
    bool m_retractBarsOnScroll;
    bool m_notifyDownloads;
    bool m_barsHidden;
    bool m_fullscreen;
    bool m_findBarVisible;
    bool m_sheetOpen;
    bool m_engineStarted;
    int m_findActiveMatch;
    int m_findTotalMatches;
    int m_ramUsedMb;
    qint64 m_selectedFolderId;
    QString m_lastHistoryQuery;

    bb::cascades::ArrayDataModel* m_tabsModel;
    bb::cascades::ArrayDataModel* m_bookmarksModel;
    bb::cascades::ArrayDataModel* m_foldersModel;
    bb::cascades::ArrayDataModel* m_historyModel;
    bb::cascades::ArrayDataModel* m_downloadsModel;
    bb::cascades::ArrayDataModel* m_speedDialModel;
    bb::cascades::ArrayDataModel* m_adblockRulesModel;
};

#endif // ESTAGIBROWSER_UI_BROWSERAPP_HPP
