/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "BrowserApp.hpp"
#include "EngineSupervisor.hpp"
#include "ForeignViewportController.hpp"
#include "PlatformIntegration.hpp"
#include "estagibrowser/core/DownloadUtil.hpp"
#include "estagibrowser/core/IpcProtocol.hpp"

#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/Container>
#include <bb/cascades/ForeignWindowControl>
#include <bb/cascades/Label>
#include <bb/cascades/Page>
#include <bb/cascades/QmlDocument>
#include <bb/cascades/SceneCover>

#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QTimer>
#include <QtDeclarative/QDeclarativeError>

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

using namespace bb::cascades;
using namespace estagibrowser::core;

namespace {

QString resolveAssetsRoot() {
    char buf[1024];
    int fd = ::open("/proc/self/exefile", O_RDONLY);
    if (fd >= 0) {
        ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        ::close(fd);
        if (n > 0) {
            buf[n] = '\0';
            QString p = QString::fromUtf8(buf).trimmed();
            int sl = p.lastIndexOf('/');
            if (sl > 0) return p.left(sl) + "/assets";
        }
    }
    return "app/native/assets";
}

QString resolveAppDataDir() {
    QString home = QString::fromUtf8(::getenv("HOME") ? ::getenv("HOME") : "");
    if (home.isEmpty()) home = QDir::homePath();
    return home;
}

void removeDirRecursive(const QString& dirPath) {
    QDir dir(dirPath);
    if (!dir.exists()) return;
    QFileInfoList entries = dir.entryInfoList(QDir::NoDotAndDotDot | QDir::System | QDir::Hidden | QDir::AllDirs | QDir::Files);
    for (int i = 0; i < entries.size(); ++i) {
        QFileInfo info = entries.at(i);
        if (info.isDir()) {
            removeDirRecursive(info.absoluteFilePath());
        } else {
            QFile::remove(info.absoluteFilePath());
        }
    }
    dir.rmdir(dirPath);
}

} // namespace

BrowserApp::BrowserApp(Application* app)
    : QObject(app),
      m_app(app),
      m_supervisor(new EngineSupervisor(this)),
      m_viewport(new ForeignViewportController(this)),
      m_platform(new PlatformIntegration(app, this)),
      m_toastTimer(new QTimer(this)),
      m_searchEngine(SearchDuckDuckGo),
      m_customSearchUrl("https://duckduckgo.com/?q={query}"),
      m_graphicsMode("auto"),
      m_toastVisible(false),
      m_contextMenuVisible(false),
      m_defaultDesktopUa(false),
      m_retractBarsOnScroll(true),
      m_notifyDownloads(true),
      m_barsHidden(false),
      m_fullscreen(false),
      m_findBarVisible(false),
      m_sheetOpen(false),
      m_engineStarted(false),
      m_findActiveMatch(0),
      m_findTotalMatches(0),
      m_ramUsedMb(55),
      m_selectedFolderId(1),
      m_tabsModel(new ArrayDataModel(this)),
      m_bookmarksModel(new ArrayDataModel(this)),
      m_foldersModel(new ArrayDataModel(this)),
      m_historyModel(new ArrayDataModel(this)),
      m_downloadsModel(new ArrayDataModel(this)),
      m_speedDialModel(new ArrayDataModel(this)),
      m_adblockRulesModel(new ArrayDataModel(this)) {

    m_toastTimer->setSingleShot(true);
    m_toastTimer->setInterval(2800);
    connect(m_toastTimer, SIGNAL(timeout()), this, SLOT(onHideToastTimeout()));

    loadSettingsAndData();
    loadAdblockRules();

    m_app->installEventFilter(this);

    connect(m_viewport, SIGNAL(windowGroupChanged(QString)),
            this, SLOT(onWindowGroupChanged(QString)));
    connect(m_viewport, SIGNAL(sizeChanged(int, int)),
            this, SLOT(onViewportSizeChanged(int, int)));

    connect(m_supervisor, SIGNAL(engineReady(QString, QString, bool)),
            this, SLOT(onEngineReady(QString, QString, bool)));
    connect(m_supervisor, SIGNAL(messageReceived(QString, qint64, QVariantMap)),
            this, SLOT(onEngineMessage(QString, qint64, QVariantMap)));
    connect(m_supervisor, SIGNAL(engineCrashed(QString)),
            this, SLOT(onEngineCrashed(QString)));
    connect(m_supervisor, SIGNAL(gpuFallbackTriggered()),
            this, SLOT(onGpuFallbackTriggered()));
    connect(m_supervisor, SIGNAL(rssUpdated(qint64, qint64)),
            this, SLOT(onRssUpdated(qint64, qint64)));
    connect(m_supervisor, SIGNAL(stateChanged()),
            this, SIGNAL(engineStateChanged()));

    connect(m_platform, SIGNAL(externalUrlRequested(QString)),
            this, SLOT(onExternalUrl(QString)));
    connect(m_platform, SIGNAL(lifecycleStateChanged(QString)),
            this, SLOT(onLifecycleStateChanged(QString)));
    connect(m_platform, SIGNAL(mediaVolumeKeyPressed(int)),
            this, SLOT(onMediaVolumeKey(int)));

    // Load main Cascades QML immediately (< 2s launch time per CA-01)
    QmlDocument* qml = QmlDocument::create("asset:///main.qml").parent(this);
    qml->setContextProperty("browserApp", this);
    qml->setContextProperty("viewportCtrl", m_viewport);

    AbstractPane* root = qml->createRootObject<AbstractPane>();
    if (!root || qml->hasErrors()) {
        QString errMsg = "Erro ao carregar QML:\n";
        QList<QDeclarativeError> errs = qml->errors();
        for (int i = 0; i < errs.size(); ++i) {
            errMsg += errs.at(i).toString() + "\n";
        }
        Page* fallback = Page::create();
        Container* c = Container::create().top(24).left(24).right(24);
        c->add(Label::create(errMsg).multiline(true));
        fallback->setContent(c);
        m_app->setScene(fallback);
    } else {
        ForeignWindowControl* fw = root->findChild<ForeignWindowControl*>("webViewport");
        if (fw) {
            m_viewport->attachControl(fw);
        }
        m_app->setScene(root);
    }

    // Active Frame Cover (RNF02)
    QmlDocument* coverQml = QmlDocument::create("asset:///ActiveFrame.qml").parent(this);
    coverQml->setContextProperty("browserApp", this);
    SceneCover* cover = coverQml->createRootObject<SceneCover>();
    if (cover) {
        m_app->setCover(cover);
    }

    refreshTabsModel();
    refreshBookmarksModels();
    refreshHistoryModel();
    refreshDownloadsModel();
    refreshAdblockRulesModel();

    if (!m_viewport->windowGroup().isEmpty()) {
        ensureEngineStarted();
    }
}

BrowserApp::~BrowserApp() {
    persistSession();
    m_supervisor->stopEngine();
    m_storage.close();
}

void BrowserApp::showToastInternal(const QString& text) {
    m_toastText = text;
    m_toastVisible = true;
    m_toastTimer->start();
    emit toastStateChanged();
    emit toastMessage(text);
}

void BrowserApp::onHideToastTimeout() {
    if (!m_toastVisible) return;
    m_toastVisible = false;
    emit toastStateChanged();
}

void BrowserApp::loadSettingsAndData() {
    QString home = resolveAppDataDir();
    QDir().mkpath(home);
    QString dbPath = home + "/estagibrowser.db";

    std::string err;
    if (m_storage.open(dbPath.toUtf8().constData(), &err)) {
        m_searchEngine = UrlResolver::engineFromString(m_storage.getPref("search_engine", "duckduckgo"));
        m_customSearchUrl = QString::fromUtf8(
            m_storage.getPref("custom_search_url", "https://duckduckgo.com/?q={query}").c_str());
        m_defaultDesktopUa = m_storage.getPrefBool("default_desktop_ua", false);
        m_graphicsMode = QString::fromUtf8(m_storage.getPref("graphics_mode", "auto").c_str());
        m_retractBarsOnScroll = m_storage.getPrefBool("retract_bars_on_scroll", true);
        m_notifyDownloads = m_storage.getPrefBool("notify_downloads", true);
        m_blocker.setEnabled(m_storage.getPrefBool("adblock_enabled", true));

        int hardMb = m_storage.getPrefInt("ram_hard_limit_mb", 680);
        int maxTabs = m_storage.getPrefInt("max_live_tabs", 3);
        m_ramGovernor.setHardLimitMb(hardMb);
        m_ramGovernor.setMaxLiveTabs(maxTabs);

        if (m_storage.listBookmarks(0).empty()) {
            m_storage.addBookmark(1, "DuckDuckGo", "https://duckduckgo.com/", true);
            m_storage.addBookmark(1, "Wikipedia", "https://pt.wikipedia.org/", true);
            m_storage.addBookmark(1, "CrackBerry", "https://forums.crackberry.com/", true);
            m_storage.addBookmark(1, "GitHub", "https://github.com/", true);
        }

        std::vector<TabRecord> saved;
        int64_t savedActive = 0;
        if (m_storage.loadTabsSession(saved, savedActive) && !saved.empty()) {
            for (size_t i = 0; i < saved.size(); ++i) {
                m_tabs.restoreTabRecord(saved[i]);
            }
            if (savedActive > 0) m_tabs.switchTo(savedActive);
        }
    }

    if (m_tabs.totalTabsCount() == 0) {
        m_tabs.createTab("about:speeddial", false, m_defaultDesktopUa, 1.0);
    }
}

void BrowserApp::loadAdblockRules() {
    m_blocker.clear();
    QString defaultList = resolveAssetsRoot() + "/adblock/default_blocklist.txt";
    m_blocker.loadFromFile(defaultList.toUtf8().constData());

    std::vector<CustomAdblockRule> custom = m_storage.listCustomAdblockRules();
    for (size_t i = 0; i < custom.size(); ++i) {
        if (custom[i].enabled) {
            m_blocker.addRule(custom[i].pattern, custom[i].isException);
        }
    }
}

void BrowserApp::syncAdblockToEngine() {
    if (!m_supervisor->isEngineConnected()) return;
    m_supervisor->sendMessage(IpcProtocol::makeSetAdblockRules(
        m_supervisor->nextSeq(),
        m_blocker.isEnabled(),
        m_blocker.exportDomains(),
        m_blocker.exportExceptions()));
}

void BrowserApp::ensureEngineStarted() {
    if (m_engineStarted) return;
    QString grp = m_viewport->windowGroup();
    if (grp.isEmpty()) return;
    m_engineStarted = true;
    m_supervisor->startEngine(
        grp,
        m_viewport->windowId(),
        m_viewport->viewportWidth(),
        m_viewport->viewportHeight(),
        m_graphicsMode == "software",
        m_defaultDesktopUa,
        m_blocker.isEnabled());
}

void BrowserApp::ensureEngineTabLive(TabRecord* tab) {
    if (!tab || tab->isSpeedDial) return;
    if (!m_supervisor->isEngineConnected()) return;
    tab->isDiscarded = false;
    tab->engineAlive = true;
    m_supervisor->sendMessage(IpcProtocol::makeTabCreate(
        m_supervisor->nextSeq(),
        tab->id,
        tab->url,
        tab->desktopUserAgent,
        tab->isPrivate,
        tab->zoomFactor));
}

QString BrowserApp::currentUrl() const {
    const TabRecord* t = m_tabs.activeTab();
    if (!t || t->isSpeedDial) return "";
    return QString::fromUtf8(t->url.c_str());
}

QString BrowserApp::currentTitle() const {
    const TabRecord* t = m_tabs.activeTab();
    if (!t) return "EstagiBrowser";
    return QString::fromUtf8(t->title.c_str());
}

QString BrowserApp::currentHost() const {
    const TabRecord* t = m_tabs.activeTab();
    if (!t || t->isSpeedDial) return "Speed Dial";
    std::string h = UrlResolver::extractHost(t->url);
    return h.empty() ? QString::fromUtf8(t->url.c_str()) : QString::fromUtf8(h.c_str());
}

int BrowserApp::loadProgress() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? t->progress : 0;
}

bool BrowserApp::isLoading() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? t->isLoading : false;
}

bool BrowserApp::canGoBack() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? t->canGoBack : false;
}

bool BrowserApp::canGoForward() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? t->canGoForward : false;
}

QString BrowserApp::securityState() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? QString::fromUtf8(t->securityState.c_str()) : "neutral";
}

bool BrowserApp::isPrivateTab() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? t->isPrivate : false;
}

bool BrowserApp::isDesktopMode() const {
    const TabRecord* t = m_tabs.activeTab();
    return t ? t->desktopUserAgent : m_defaultDesktopUa;
}

int BrowserApp::zoomPercent() const {
    const TabRecord* t = m_tabs.activeTab();
    double z = t ? t->zoomFactor : 1.0;
    return static_cast<int>(z * 100.0 + 0.5);
}

bool BrowserApp::isSpeedDial() const {
    const TabRecord* t = m_tabs.activeTab();
    return !t || t->isSpeedDial;
}

bool BrowserApp::isCurrentBookmarked() const {
    const TabRecord* t = m_tabs.activeTab();
    if (!t || t->isSpeedDial || t->url.empty()) return false;
    return m_storage.isBookmarked(t->url);
}

bool BrowserApp::engineCrashed() const { return m_supervisor->isEngineCrashed(); }
QString BrowserApp::engineMode() const { return m_supervisor->engineMode(); }
QString BrowserApp::gpuBackend() const { return m_supervisor->gpuBackend(); }
QString BrowserApp::crashMessage() const { return m_supervisor->crashMessage(); }

QString BrowserApp::searchEngineName() const {
    return QString::fromUtf8(UrlResolver::engineToString(m_searchEngine).c_str());
}

void BrowserApp::navigateToInput(const QString& input) {
    QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) return;

    UrlResolveResult res = UrlResolver::resolve(
        trimmed.toUtf8().constData(),
        m_searchEngine,
        m_customSearchUrl.toUtf8().constData());

    TabRecord* tab = m_tabs.activeTab();
    if (!tab) {
        int64_t tid = m_tabs.createTab(res.resolvedUrl, false, m_defaultDesktopUa, 1.0);
        tab = m_tabs.findTab(tid);
    }
    if (!tab) return;

    std::string matched;
    if (m_blocker.shouldBlockUrl(res.resolvedUrl, &matched)) {
        emit adblockCountChanged();
        showToastInternal(QString("Bloqueado pelo filtro: %1").arg(QString::fromUtf8(matched.c_str())));
        return;
    }

    tab->url = res.resolvedUrl;
    tab->title = res.host.empty() ? res.resolvedUrl : res.host;
    tab->isSpeedDial = false;
    tab->isDiscarded = false;
    tab->isLoading = true;
    tab->progress = 10;
    tab->securityState = (res.resolvedUrl.compare(0, 8, "https://") == 0) ? "secure" : "neutral";
    m_barsHidden = false;

    ensureEngineStarted();
    if (m_supervisor->isEngineConnected()) {
        if (!tab->engineAlive) {
            tab->engineAlive = true;
            m_supervisor->sendMessage(IpcProtocol::makeTabCreate(
                m_supervisor->nextSeq(), tab->id, tab->url,
                tab->desktopUserAgent, tab->isPrivate, tab->zoomFactor));
        } else {
            m_supervisor->sendMessage(IpcProtocol::makeNavigate(
                m_supervisor->nextSeq(), tab->id, tab->url));
        }
    }

    emit activeTabChanged();
    emit uiStateChanged();
    refreshTabsModel();
    persistSession();
}

void BrowserApp::goBack() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    m_supervisor->sendMessage(IpcProtocol::makeSimpleTabCmd("back", m_supervisor->nextSeq(), tab->id));
}

void BrowserApp::goForward() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    m_supervisor->sendMessage(IpcProtocol::makeSimpleTabCmd("forward", m_supervisor->nextSeq(), tab->id));
}

void BrowserApp::reload(bool bypassCache) {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    if (m_supervisor->isEngineCrashed()) {
        restartEngine();
        return;
    }
    m_supervisor->sendMessage(IpcProtocol::makeReload(m_supervisor->nextSeq(), tab->id, bypassCache));
}

void BrowserApp::stopLoading() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    tab->isLoading = false;
    m_supervisor->sendMessage(IpcProtocol::makeSimpleTabCmd("stop", m_supervisor->nextSeq(), tab->id));
    emit activeTabChanged();
}

void BrowserApp::goHomeSpeedDial() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab) return;
    tab->isSpeedDial = true;
    tab->url = "about:speeddial";
    tab->title = "Speed Dial";
    tab->isLoading = false;
    tab->progress = 0;
    tab->securityState = "neutral";
    m_barsHidden = false;
    m_shortcuts.setPageInputFocused(false);
    emit activeTabChanged();
    emit uiStateChanged();
    refreshTabsModel();
    persistSession();
}

void BrowserApp::createNewTab(bool isPrivate, const QString& url) {
    QString clean = url.trimmed();
    std::string initialUrl = clean.isEmpty() ? std::string("about:speeddial")
                                             : UrlResolver::resolve(clean.toUtf8().constData(),
                                                                    m_searchEngine,
                                                                    m_customSearchUrl.toUtf8().constData()).resolvedUrl;
    int64_t tid = m_tabs.createTab(initialUrl, isPrivate, m_defaultDesktopUa, 1.0);
    TabRecord* tab = m_tabs.findTab(tid);

    std::vector<int64_t> lru = m_tabs.lruDiscardCandidates();
    int excess = m_tabs.liveTabsCount() - m_ramGovernor.config().maxLiveTabs;
    for (int i = 0; i < excess && i < static_cast<int>(lru.size()); ++i) {
        m_tabs.markDiscarded(lru[i]);
        m_supervisor->sendMessage(IpcProtocol::makeTabDiscard(m_supervisor->nextSeq(), lru[i]));
    }

    if (tab && !tab->isSpeedDial) {
        ensureEngineStarted();
        if (m_supervisor->isEngineConnected()) {
            ensureEngineTabLive(tab);
        }
    }

    m_barsHidden = false;
    m_shortcuts.setPageInputFocused(false);
    emit activeTabChanged();
    emit uiStateChanged();
    emit tabsChanged();
    refreshTabsModel();
    persistSession();
}

void BrowserApp::switchToTab(int tabId) {
    bool needsRestore = false;
    if (!m_tabs.switchTo(static_cast<int64_t>(tabId), &needsRestore)) return;
    TabRecord* tab = m_tabs.activeTab();
    if (tab && !tab->isSpeedDial && m_supervisor->isEngineConnected()) {
        if (needsRestore || !tab->engineAlive) {
            ensureEngineTabLive(tab);
        } else {
            m_supervisor->sendMessage(IpcProtocol::makeTabSwitch(
                m_supervisor->nextSeq(), tab->id, tab->desktopUserAgent, tab->zoomFactor));
        }
    }
    m_barsHidden = false;
    m_shortcuts.setPageInputFocused(false);
    emit activeTabChanged();
    emit uiStateChanged();
    emit tabsChanged();
    refreshTabsModel();
    persistSession();
}

void BrowserApp::closeTab(int tabId) {
    m_supervisor->sendMessage(IpcProtocol::makeTabClose(m_supervisor->nextSeq(), static_cast<int64_t>(tabId)));
    m_tabs.closeTab(static_cast<int64_t>(tabId));
    if (m_tabs.totalTabsCount() == 0) {
        m_tabs.createTab("about:speeddial", false, m_defaultDesktopUa, 1.0);
    } else {
        TabRecord* act = m_tabs.activeTab();
        if (act && !act->isSpeedDial) {
            if (act->isDiscarded || !act->engineAlive) ensureEngineTabLive(act);
            else m_supervisor->sendMessage(IpcProtocol::makeTabSwitch(
                m_supervisor->nextSeq(), act->id, act->desktopUserAgent, act->zoomFactor));
        }
    }
    emit activeTabChanged();
    emit tabsChanged();
    refreshTabsModel();
    persistSession();
}

void BrowserApp::discardTab(int tabId) {
    if (static_cast<int64_t>(tabId) == m_tabs.activeTabId()) {
        showToastInternal("Nao e possivel descartar a aba em exibicao.");
        return;
    }
    if (m_tabs.markDiscarded(static_cast<int64_t>(tabId))) {
        m_supervisor->sendMessage(IpcProtocol::makeTabDiscard(m_supervisor->nextSeq(), static_cast<int64_t>(tabId)));
        emit tabsChanged();
        refreshTabsModel();
    }
}

void BrowserApp::toggleDesktopMode() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab) return;
    tab->desktopUserAgent = !tab->desktopUserAgent;
    m_supervisor->sendMessage(IpcProtocol::makeSetUserAgent(
        m_supervisor->nextSeq(), tab->id, tab->desktopUserAgent));
    emit activeTabChanged();
    refreshTabsModel();
    persistSession();
    showToastInternal(tab->desktopUserAgent ? "User-Agent: Desktop ativado" : "User-Agent: Mobile Q5 ativado");
}

void BrowserApp::zoomIn() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab) return;
    tab->zoomFactor += 0.15;
    if (tab->zoomFactor > 2.5) tab->zoomFactor = 2.5;
    m_supervisor->sendMessage(IpcProtocol::makeSetZoom(m_supervisor->nextSeq(), tab->id, tab->zoomFactor));
    emit activeTabChanged();
}

void BrowserApp::zoomOut() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab) return;
    tab->zoomFactor -= 0.15;
    if (tab->zoomFactor < 0.5) tab->zoomFactor = 0.5;
    m_supervisor->sendMessage(IpcProtocol::makeSetZoom(m_supervisor->nextSeq(), tab->id, tab->zoomFactor));
    emit activeTabChanged();
}

void BrowserApp::zoomReset() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab) return;
    tab->zoomFactor = 1.0;
    m_supervisor->sendMessage(IpcProtocol::makeSetZoom(m_supervisor->nextSeq(), tab->id, 1.0));
    emit activeTabChanged();
}

void BrowserApp::openFindInPage() {
    m_findBarVisible = true;
    emit uiStateChanged();
    emit openFindRequested();
}

void BrowserApp::findInPage(const QString& query, bool forward) {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    m_supervisor->sendMessage(IpcProtocol::makeFindInPage(
        m_supervisor->nextSeq(), tab->id, query.toUtf8().constData(), forward, false, true));
}

void BrowserApp::closeFindInPage() {
    m_findBarVisible = false;
    m_findActiveMatch = 0;
    m_findTotalMatches = 0;
    TabRecord* tab = m_tabs.activeTab();
    if (tab && !tab->isSpeedDial) {
        m_supervisor->sendMessage(IpcProtocol::makeSimpleTabCmd("find_stop", m_supervisor->nextSeq(), tab->id));
    }
    m_shortcuts.setUiInputFocused(false);
    emit uiStateChanged();
}

void BrowserApp::toggleCurrentBookmark() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial || tab->url.empty()) return;
    if (m_storage.isBookmarked(tab->url)) {
        std::vector<BookmarkItem> all = m_storage.listBookmarks(0);
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].url == tab->url) {
                m_storage.deleteBookmark(all[i].id);
            }
        }
        showToastInternal("Favorito removido.");
    } else {
        m_storage.addBookmark(m_selectedFolderId, tab->title, tab->url, false);
        showToastInternal("Adicionado aos favoritos.");
    }
    emit activeTabChanged();
    refreshBookmarksModels();
}

void BrowserApp::createBookmarkFolder(const QString& name) {
    QString clean = name.trimmed();
    if (clean.isEmpty()) return;
    int64_t fid = m_storage.createFolder(clean.toUtf8().constData(), 0);
    if (fid > 0) m_selectedFolderId = fid;
    refreshBookmarksModels();
}

void BrowserApp::selectBookmarkFolder(int folderId) {
    m_selectedFolderId = folderId > 0 ? folderId : 1;
    refreshBookmarksModels();
}

void BrowserApp::setBookmarkPinned(int bookmarkId, bool pinned) {
    m_storage.setBookmarkPinned(static_cast<int64_t>(bookmarkId), pinned);
    refreshBookmarksModels();
}

void BrowserApp::deleteBookmark(int bookmarkId) {
    m_storage.deleteBookmark(static_cast<int64_t>(bookmarkId));
    emit activeTabChanged();
    refreshBookmarksModels();
}

void BrowserApp::searchHistory(const QString& query) {
    m_lastHistoryQuery = query;
    refreshHistoryModel(query);
}

void BrowserApp::deleteHistoryEntry(int id) {
    m_storage.deleteHistoryItem(static_cast<int64_t>(id));
    refreshHistoryModel(m_lastHistoryQuery);
}

void BrowserApp::clearHistory() {
    m_storage.clearHistory();
    refreshHistoryModel(m_lastHistoryQuery);
    showToastInternal("Historico limpo.");
}

void BrowserApp::clearBrowsingData(bool cache, bool cookies, bool history, bool session) {
    if (history) {
        m_storage.clearHistory();
        refreshHistoryModel();
    }
    if (session) {
        m_storage.clearTabsSession();
    }
    QString profileDir = resolveAppDataDir() + "/chromium_profile";
    if (cache) {
        removeDirRecursive(profileDir + "/Cache");
        removeDirRecursive(profileDir + "/Code Cache");
    }
    if (cookies) {
        QFile::remove(profileDir + "/Cookies");
        QFile::remove(profileDir + "/Cookies-journal");
        removeDirRecursive(profileDir + "/Local Storage");
    }
    if ((cache || cookies) && m_supervisor->isEngineConnected()) {
        m_supervisor->sendMessage(IpcProtocol::makeClearBrowsingData(
            m_supervisor->nextSeq(), cache, cookies, cookies));
    }
    showToastInternal("Dados selecionados limpos.");
}

void BrowserApp::pauseDownload(const QString& id) {
    m_supervisor->sendMessage(IpcProtocol::makeDownloadAction(
        m_supervisor->nextSeq(), id.toUtf8().constData(), "pause"));
    m_storage.updateDownloadProgress(id.toUtf8().constData(), 0, 0, "paused");
    refreshDownloadsModel();
}

void BrowserApp::resumeDownload(const QString& id) {
    m_supervisor->sendMessage(IpcProtocol::makeDownloadAction(
        m_supervisor->nextSeq(), id.toUtf8().constData(), "resume"));
    m_storage.updateDownloadProgress(id.toUtf8().constData(), 0, 0, "downloading");
    refreshDownloadsModel();
}

void BrowserApp::cancelDownload(const QString& id) {
    m_supervisor->sendMessage(IpcProtocol::makeDownloadAction(
        m_supervisor->nextSeq(), id.toUtf8().constData(), "cancel"));
    m_storage.updateDownloadProgress(id.toUtf8().constData(), 0, 0, "canceled");
    refreshDownloadsModel();
}

void BrowserApp::openDownload(const QString& targetPath, const QString& mimeType) {
    m_platform->openDownloadedFile(targetPath, mimeType);
}

void BrowserApp::shareDownload(const QString& targetPath, const QString& filename) {
    m_platform->shareUrl("file://" + targetPath, filename);
}

void BrowserApp::deleteDownloadEntry(const QString& id) {
    m_storage.deleteDownload(id.toUtf8().constData());
    refreshDownloadsModel();
}

void BrowserApp::shareCurrentPage() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    m_platform->shareUrl(QString::fromUtf8(tab->url.c_str()), QString::fromUtf8(tab->title.c_str()));
}

void BrowserApp::copyCurrentUrl() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial) return;
    m_platform->copyToClipboard(QString::fromUtf8(tab->url.c_str()));
    showToastInternal("URL copiada para a area de transferencia.");
}

void BrowserApp::pasteToPage() {
    TabRecord* tab = m_tabs.activeTab();
    if (!tab || tab->isSpeedDial || !m_supervisor->isEngineConnected()) return;
    QString text = m_platform->readFromClipboard();
    if (text.isEmpty()) {
        showToastInternal("Area de transferencia vazia.");
        return;
    }
    m_supervisor->sendMessage(IpcProtocol::makeClipboardPaste(
        m_supervisor->nextSeq(), tab->id, text.toUtf8().constData()));
}

QString BrowserApp::clipboardText() const {
    return m_platform->readFromClipboard();
}

void BrowserApp::dismissContextMenu() {
    if (!m_contextMenuVisible) return;
    m_contextMenuVisible = false;
    m_contextLinkUrl.clear();
    m_contextSelectionText.clear();
    emit contextMenuChanged();
}

void BrowserApp::openContextLinkInNewTab() {
    QString link = m_contextLinkUrl;
    dismissContextMenu();
    if (!link.isEmpty()) {
        createNewTab(isPrivateTab(), link);
    }
}

void BrowserApp::copyContextLink() {
    QString text = !m_contextLinkUrl.isEmpty() ? m_contextLinkUrl : m_contextSelectionText;
    dismissContextMenu();
    if (!text.isEmpty()) {
        m_platform->copyToClipboard(text);
        showToastInternal("Copiado para a area de transferencia.");
    }
}

void BrowserApp::shareContextLink() {
    QString url = m_contextLinkUrl;
    dismissContextMenu();
    if (!url.isEmpty()) {
        m_platform->shareUrl(url, "");
    }
}

void BrowserApp::addCustomAdblockRule(const QString& pattern) {
    QString clean = pattern.trimmed();
    if (clean.isEmpty()) return;
    bool isExc = clean.startsWith("@@||");
    m_storage.addCustomAdblockRule(clean.toUtf8().constData(), isExc);
    loadAdblockRules();
    syncAdblockToEngine();
    refreshAdblockRulesModel();
}

void BrowserApp::deleteCustomAdblockRule(int id) {
    m_storage.deleteCustomAdblockRule(static_cast<int64_t>(id));
    loadAdblockRules();
    syncAdblockToEngine();
    refreshAdblockRulesModel();
}

void BrowserApp::setAdblockEnabled(bool enabled) {
    m_blocker.setEnabled(enabled);
    m_storage.setPref("adblock_enabled", enabled ? "1" : "0");
    syncAdblockToEngine();
    emit settingsChanged();
}

void BrowserApp::setRamHardLimitMb(int mb) {
    m_ramGovernor.setHardLimitMb(mb);
    char buf[32];
    ::snprintf(buf, sizeof(buf), "%d", m_ramGovernor.config().hardLimitMb);
    m_storage.setPref("ram_hard_limit_mb", buf);
    emit settingsChanged();
}

void BrowserApp::setMaxLiveTabs(int count) {
    m_ramGovernor.setMaxLiveTabs(count);
    char buf[32];
    ::snprintf(buf, sizeof(buf), "%d", m_ramGovernor.config().maxLiveTabs);
    m_storage.setPref("max_live_tabs", buf);
    emit settingsChanged();
}

void BrowserApp::setSearchEngine(const QString& engineName, const QString& customUrl) {
    m_searchEngine = UrlResolver::engineFromString(engineName.toUtf8().constData());
    m_storage.setPref("search_engine", UrlResolver::engineToString(m_searchEngine));
    if (!customUrl.trimmed().isEmpty()) {
        m_customSearchUrl = customUrl.trimmed();
        m_storage.setPref("custom_search_url", m_customSearchUrl.toUtf8().constData());
    }
    emit settingsChanged();
}

void BrowserApp::setDefaultDesktopUa(bool desktop) {
    m_defaultDesktopUa = desktop;
    m_storage.setPref("default_desktop_ua", desktop ? "1" : "0");
    emit settingsChanged();
}

void BrowserApp::setGraphicsMode(const QString& mode) {
    m_graphicsMode = (mode == "software") ? "software" : "auto";
    m_storage.setPref("graphics_mode", m_graphicsMode.toUtf8().constData());
    emit settingsChanged();
}

void BrowserApp::setRetractBarsOnScroll(bool enabled) {
    m_retractBarsOnScroll = enabled;
    m_storage.setPref("retract_bars_on_scroll", enabled ? "1" : "0");
    if (!enabled) m_barsHidden = false;
    emit settingsChanged();
    emit uiStateChanged();
}

void BrowserApp::setNotifyDownloads(bool enabled) {
    m_notifyDownloads = enabled;
    m_storage.setPref("notify_downloads", enabled ? "1" : "0");
    emit settingsChanged();
}

void BrowserApp::setUiInputFocused(bool focused) {
    m_shortcuts.setUiInputFocused(focused);
    emit uiStateChanged();
}

void BrowserApp::setBarsHidden(bool hidden) {
    if (m_barsHidden == hidden) return;
    m_barsHidden = hidden;
    emit uiStateChanged();
}

void BrowserApp::setSheetOpen(bool open) {
    m_sheetOpen = open;
    if (!open) m_shortcuts.setUiInputFocused(false);
}

void BrowserApp::exitFullscreen() {
    if (!m_fullscreen) return;
    m_fullscreen = false;
    m_barsHidden = false;
    m_shortcuts.setFullscreenActive(false);
    TabRecord* tab = m_tabs.activeTab();
    if (tab && !tab->isSpeedDial) {
        m_supervisor->sendMessage(IpcProtocol::makeSimpleTabCmd("exit_fullscreen", m_supervisor->nextSeq(), tab->id));
    }
    emit uiStateChanged();
}

void BrowserApp::restartEngine() {
    m_tabs.markAllEngineDead();
    m_engineStarted = false;
    ensureEngineStarted();
}

bool BrowserApp::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress && !m_sheetOpen) {
        QKeyEvent* ke = static_cast<QKeyEvent*>(event);
        bool shift = (ke->modifiers() & Qt::ShiftModifier) != 0;
        bool alt = (ke->modifiers() & Qt::AltModifier) != 0;
        bool ctrl = (ke->modifiers() & Qt::ControlModifier) != 0;

        ShortcutAction act = m_shortcuts.routeKey(ke->key(), shift, alt, ctrl);
        TabRecord* tab = m_tabs.activeTab();

        switch (act) {
            case ActionEscape:
                if (m_contextMenuVisible) { dismissContextMenu(); return true; }
                if (m_findBarVisible) { closeFindInPage(); return true; }
                if (m_fullscreen) { exitFullscreen(); return true; }
                if (m_shortcuts.isPageInputFocused() && tab) {
                    m_shortcuts.setPageInputFocused(false);
                    m_supervisor->sendMessage(IpcProtocol::makeFocusState(m_supervisor->nextSeq(), tab->id, false));
                    emit uiStateChanged();
                    return true;
                }
                return false;
            case ActionScrollTop:
            case ActionScrollBottom:
            case ActionScrollPageDown:
            case ActionScrollPageUp:
                if (tab && !tab->isSpeedDial) {
                    m_supervisor->sendMessage(IpcProtocol::makeKeyEvent(
                        m_supervisor->nextSeq(), tab->id, "press", ke->key(), "", 0,
                        ShortcutController::engineScrollCommand(act)));
                    return true;
                }
                break;
            case ActionReload:
                if (tab && !tab->isSpeedDial) { reload(false); return true; }
                break;
            case ActionFocusAddressBar:
                m_barsHidden = false;
                emit uiStateChanged();
                emit focusAddressBarRequested();
                return true;
            case ActionNewTab:
                createNewTab(false, "");
                return true;
            case ActionCloseTab:
                if (tab) { closeTab(static_cast<int>(tab->id)); return true; }
                break;
            case ActionFindInPage:
                if (tab && !tab->isSpeedDial) { openFindInPage(); return true; }
                break;
            case ActionZoomIn:
                if (tab && !tab->isSpeedDial) { zoomIn(); return true; }
                break;
            case ActionZoomOut:
                if (tab && !tab->isSpeedDial) { zoomOut(); return true; }
                break;
            case ActionZoomReset:
                if (tab && !tab->isSpeedDial) { zoomReset(); return true; }
                break;
            case ActionOpenBookmarks:
                emit openBookmarksRequested();
                return true;
            case ActionOpenHistory:
                emit openHistoryRequested();
                return true;
            case ActionOpenDownloads:
                emit openDownloadsRequested();
                return true;
            case ActionNavigateBack:
                if (tab && !tab->isSpeedDial && tab->canGoBack) { goBack(); return true; }
                break;
            case ActionPassThrough:
                // Forward UTF-8 composed text (PT-BR accents) to focused web input field (RTA06 / CA-04)
                if (m_shortcuts.isPageInputFocused() && !m_shortcuts.isUiInputFocused() &&
                    tab && !tab->isSpeedDial && !ke->text().isEmpty() &&
                    m_supervisor->isEngineConnected()) {
                    m_supervisor->sendMessage(IpcProtocol::makeTextInput(
                        m_supervisor->nextSeq(), tab->id, ke->text().toUtf8().constData()));
                }
                break;
            case ActionNone:
            default:
                break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void BrowserApp::onWindowGroupChanged(const QString& /*group*/) {
    ensureEngineStarted();
}

void BrowserApp::onViewportSizeChanged(int width, int height) {
    if (m_supervisor->isEngineConnected()) {
        m_supervisor->sendMessage(IpcProtocol::makeResize(m_supervisor->nextSeq(), width, height));
    }
}

void BrowserApp::onEngineReady(const QString& /*engineMode*/, const QString& /*gpuBackend*/, bool /*attached*/) {
    syncAdblockToEngine();
    m_supervisor->sendMessage(IpcProtocol::makeResize(
        m_supervisor->nextSeq(), m_viewport->viewportWidth(), m_viewport->viewportHeight()));

    TabRecord* act = m_tabs.activeTab();
    if (act && !act->isSpeedDial && !act->url.empty()) {
        ensureEngineTabLive(act);
    }
    emit engineStateChanged();
}

void BrowserApp::onEngineMessage(const QString& type, qint64 tabId, const QVariantMap& payload) {
    TabRecord* tab = m_tabs.findTab(tabId);

    if (type == "url_changed" && tab) {
        std::string newUrl = payload.value("url").toString().toUtf8().constData();
        bool mainFrame = payload.value("is_main_frame", true).toBool();
        if (mainFrame && !newUrl.empty()) {
            tab->url = newUrl;
            tab->isSpeedDial = (newUrl == "about:speeddial");
            m_storage.recordHistory(tab->url, tab->title, tab->isPrivate);
            refreshHistoryModel(m_lastHistoryQuery);
            refreshTabsModel();
            if (tabId == m_tabs.activeTabId()) emit activeTabChanged();
        }
    } else if (type == "title_changed" && tab) {
        tab->title = payload.value("title").toString().toUtf8().constData();
        if (!tab->isPrivate) m_storage.recordHistory(tab->url, tab->title, false);
        refreshTabsModel();
        if (tabId == m_tabs.activeTabId()) emit activeTabChanged();
    } else if (type == "load_progress" && tab) {
        tab->progress = payload.value("progress", 0).toInt();
        tab->isLoading = payload.value("is_loading", false).toBool();
        if (tabId == m_tabs.activeTabId()) emit activeTabChanged();
    } else if (type == "security_state" && tab) {
        tab->securityState = payload.value("state", "neutral").toString().toUtf8().constData();
        if (tabId == m_tabs.activeTabId()) {
            m_securityDetail = payload.value("detail", "").toString();
            emit activeTabChanged();
        }
    } else if (type == "nav_state" && tab) {
        tab->canGoBack = payload.value("can_go_back", false).toBool();
        tab->canGoForward = payload.value("can_go_forward", false).toBool();
        if (tabId == m_tabs.activeTabId()) emit activeTabChanged();
    } else if (type == "scroll_changed" && tab) {
        int deltaY = payload.value("delta_y", 0).toInt();
        bool atTop = payload.value("at_top", false).toBool();
        tab->scrollY = payload.value("scroll_y", 0).toInt();
        if (m_retractBarsOnScroll && tabId == m_tabs.activeTabId() && !tab->isSpeedDial) {
            if (atTop || deltaY < -20) {
                setBarsHidden(false);
            } else if (deltaY > 24) {
                setBarsHidden(true);
            }
        }
    } else if (type == "input_focus_changed") {
        bool focused = payload.value("focused", false).toBool();
        m_shortcuts.setPageInputFocused(focused);
        emit uiStateChanged();
    } else if (type == "find_result") {
        m_findActiveMatch = payload.value("active_match", 0).toInt();
        m_findTotalMatches = payload.value("total_matches", 0).toInt();
        emit uiStateChanged();
    } else if (type == "context_menu_requested") {
        m_contextLinkUrl = payload.value("link_url").toString();
        m_contextSelectionText = payload.value("selection_text").toString();
        if (!m_contextLinkUrl.isEmpty() || !m_contextSelectionText.isEmpty()) {
            m_contextMenuVisible = true;
            emit contextMenuChanged();
        }
    } else if (type == "download_requested") {
        DownloadItem d;
        d.id = payload.value("download_id").toString().toUtf8().constData();
        d.url = payload.value("url").toString().toUtf8().constData();
        d.filename = payload.value("filename").toString().toUtf8().constData();
        d.targetPath = payload.value("target_path").toString().toUtf8().constData();
        d.mimeType = payload.value("mime_type", "application/octet-stream").toString().toUtf8().constData();
        d.totalBytes = payload.value("total_bytes", 0).toLongLong();
        d.receivedBytes = 0;
        d.status = "downloading";
        if (tab) tab->hasActiveDownload = true;
        m_storage.upsertDownload(d);
        refreshDownloadsModel();
        showToastInternal(QString("Baixando: %1").arg(QString::fromUtf8(d.filename.c_str())));
    } else if (type == "download_progress") {
        std::string did = payload.value("download_id").toString().toUtf8().constData();
        int64_t recvB = payload.value("received_bytes", 0).toLongLong();
        int64_t totB = payload.value("total_bytes", 0).toLongLong();
        std::string st = payload.value("state", "downloading").toString().toUtf8().constData();
        m_storage.updateDownloadProgress(did, recvB, totB, st);
        refreshDownloadsModel();
    } else if (type == "download_finished") {
        std::string did = payload.value("download_id").toString().toUtf8().constData();
        bool ok = payload.value("success", false).toBool();
        std::string err = payload.value("error", "").toString().toUtf8().constData();
        QString targetPath = payload.value("target_path").toString();
        m_storage.updateDownloadProgress(did, 0, 0, ok ? "completed" : "failed", err);
        if (tab) tab->hasActiveDownload = false;
        refreshDownloadsModel();
        if (m_notifyDownloads) {
            m_platform->notifyDownloadComplete(QFileInfo(targetPath).fileName(), ok);
        }
        showToastInternal(ok ? QString("Concluido: %1").arg(QFileInfo(targetPath).fileName())
                             : QString("Falha no download"));
    } else if (type == "clipboard_copy") {
        m_platform->copyToClipboard(payload.value("text").toString());
        showToastInternal("Texto copiado.");
    } else if (type == "fullscreen_changed") {
        m_fullscreen = payload.value("fullscreen", false).toBool();
        m_barsHidden = m_fullscreen;
        m_shortcuts.setFullscreenActive(m_fullscreen);
        emit uiStateChanged();
    } else if (type == "media_state" && tab) {
        bool playing = payload.value("playing", false).toBool();
        bool hasAudio = payload.value("has_audio", false).toBool();
        tab->isPlayingMedia = playing;
        m_platform->setMediaVolumeCaptureEnabled(playing && hasAudio);
        refreshTabsModel();
    } else if (type == "adblock_hit") {
        m_blocker.recordBlockedHit();
        emit adblockCountChanged();
    } else if (type == "tab_discarded" && tab) {
        m_tabs.markDiscarded(tabId);
        emit tabsChanged();
        refreshTabsModel();
    }
}

void BrowserApp::onEngineCrashed(const QString& /*reason*/) {
    m_tabs.markAllEngineDead();
    m_shortcuts.setPageInputFocused(false);
    m_platform->setMediaVolumeCaptureEnabled(false);
    emit engineStateChanged();
    emit uiStateChanged();
}

void BrowserApp::onGpuFallbackTriggered() {
    m_tabs.markAllEngineDead();
    showToastInternal("Alternando para Skia CPU (fallback EGL -> software).");
    emit engineStateChanged();
}

void BrowserApp::onRssUpdated(qint64 uiRssKb, qint64 engineRssKb) {
    applyMemoryPolicy(uiRssKb, engineRssKb);
}

void BrowserApp::applyMemoryPolicy(qint64 uiRssKb, qint64 engineRssKb) {
    MemoryDecision dec = m_ramGovernor.evaluate(uiRssKb, engineRssKb, m_tabs);
    if (dec.combinedMb != m_ramUsedMb) {
        m_ramUsedMb = dec.combinedMb;
        emit memoryChanged();
    }

    if (dec.trimCritical) {
        m_supervisor->sendMessage(IpcProtocol::makeTrimMemory(m_supervisor->nextSeq(), "critical"));
    } else if (dec.trimModerate) {
        m_supervisor->sendMessage(IpcProtocol::makeTrimMemory(m_supervisor->nextSeq(), "moderate"));
    }

    if (!dec.tabsToDiscard.empty()) {
        for (size_t i = 0; i < dec.tabsToDiscard.size(); ++i) {
            m_tabs.markDiscarded(dec.tabsToDiscard[i]);
            m_supervisor->sendMessage(IpcProtocol::makeTabDiscard(m_supervisor->nextSeq(), dec.tabsToDiscard[i]));
        }
        emit tabsChanged();
        refreshTabsModel();
    }
}

void BrowserApp::onExternalUrl(const QString& url) {
    createNewTab(false, url);
}

void BrowserApp::onLifecycleStateChanged(const QString& state) {
    if (m_supervisor->isEngineConnected()) {
        m_supervisor->sendMessage(IpcProtocol::makeLifecycleState(
            m_supervisor->nextSeq(), state.toUtf8().constData()));
    }
    if (state != "foreground") {
        persistSession();
    }
}

void BrowserApp::onMediaVolumeKey(int delta) {
    TabRecord* tab = m_tabs.activeTab();
    if (tab && m_supervisor->isEngineConnected()) {
        m_supervisor->sendMessage(IpcProtocol::makeMediaVolume(m_supervisor->nextSeq(), tab->id, delta));
    }
}

void BrowserApp::refreshTabsModel() {
    m_tabsModel->clear();
    const std::vector<TabRecord>& list = m_tabs.tabs();
    int64_t actId = m_tabs.activeTabId();
    for (size_t i = 0; i < list.size(); ++i) {
        const TabRecord& t = list[i];
        QVariantMap item;
        item["id"] = static_cast<int>(t.id);
        item["title"] = QString::fromUtf8(t.title.c_str());
        item["url"] = QString::fromUtf8(t.url.c_str());
        item["isActive"] = (t.id == actId);
        item["isPrivate"] = t.isPrivate;
        item["isDesktop"] = t.desktopUserAgent;
        item["isDiscarded"] = t.isDiscarded;
        item["isPlayingMedia"] = t.isPlayingMedia;
        item["isSpeedDial"] = t.isSpeedDial;
        item["statusLabel"] = t.isSpeedDial ? QString("Speed Dial")
                            : (t.isDiscarded ? QString("Descartada (RAM)")
                            : (t.id == actId ? QString("Ativa") : QString("Em RAM")));
        m_tabsModel->append(item);
    }
}

void BrowserApp::refreshBookmarksModels() {
    m_foldersModel->clear();
    std::vector<BookmarkFolder> folders = m_storage.listFolders();
    for (size_t i = 0; i < folders.size(); ++i) {
        QVariantMap m;
        m["id"] = static_cast<int>(folders[i].id);
        m["name"] = QString::fromUtf8(folders[i].name.c_str());
        m["selected"] = (folders[i].id == m_selectedFolderId);
        m_foldersModel->append(m);
    }

    m_bookmarksModel->clear();
    std::vector<BookmarkItem> bms = m_storage.listBookmarks(m_selectedFolderId);
    for (size_t i = 0; i < bms.size(); ++i) {
        QVariantMap m;
        m["id"] = static_cast<int>(bms[i].id);
        m["folderId"] = static_cast<int>(bms[i].folderId);
        m["title"] = QString::fromUtf8(bms[i].title.c_str());
        m["url"] = QString::fromUtf8(bms[i].url.c_str());
        m["isPinned"] = bms[i].isPinned;
        m_bookmarksModel->append(m);
    }

    m_speedDialModel->clear();
    std::vector<BookmarkItem> pinned = m_storage.listPinnedBookmarks();
    for (size_t i = 0; i < pinned.size(); ++i) {
        QVariantMap m;
        m["id"] = static_cast<int>(pinned[i].id);
        m["title"] = QString::fromUtf8(pinned[i].title.c_str());
        m["url"] = QString::fromUtf8(pinned[i].url.c_str());
        std::string host = UrlResolver::extractHost(pinned[i].url);
        m["host"] = QString::fromUtf8(host.c_str());
        m_speedDialModel->append(m);
    }
}

void BrowserApp::refreshHistoryModel(const QString& query) {
    m_historyModel->clear();
    std::vector<HistoryEntry> hist = m_storage.searchHistory(query.toUtf8().constData(), 100);
    for (size_t i = 0; i < hist.size(); ++i) {
        QVariantMap m;
        m["id"] = static_cast<int>(hist[i].id);
        m["title"] = QString::fromUtf8(hist[i].title.c_str());
        m["url"] = QString::fromUtf8(hist[i].url.c_str());
        m["visitCount"] = hist[i].visitCount;
        m_historyModel->append(m);
    }
}

void BrowserApp::refreshDownloadsModel() {
    m_downloadsModel->clear();
    std::vector<DownloadItem> dls = m_storage.listDownloads(100);
    for (size_t i = 0; i < dls.size(); ++i) {
        QVariantMap m;
        m["id"] = QString::fromUtf8(dls[i].id.c_str());
        m["filename"] = QString::fromUtf8(dls[i].filename.c_str());
        m["url"] = QString::fromUtf8(dls[i].url.c_str());
        m["targetPath"] = QString::fromUtf8(dls[i].targetPath.c_str());
        m["mimeType"] = QString::fromUtf8(dls[i].mimeType.c_str());
        m["totalBytes"] = static_cast<qlonglong>(dls[i].totalBytes);
        m["receivedBytes"] = static_cast<qlonglong>(dls[i].receivedBytes);
        m["status"] = QString::fromUtf8(dls[i].status.c_str());
        m_downloadsModel->append(m);
    }
}

void BrowserApp::refreshAdblockRulesModel() {
    m_adblockRulesModel->clear();
    std::vector<CustomAdblockRule> rules = m_storage.listCustomAdblockRules();
    for (size_t i = 0; i < rules.size(); ++i) {
        QVariantMap m;
        m["id"] = static_cast<int>(rules[i].id);
        m["pattern"] = QString::fromUtf8(rules[i].pattern.c_str());
        m["isException"] = rules[i].isException;
        m_adblockRulesModel->append(m);
    }
}

void BrowserApp::persistSession() {
    m_storage.saveTabsSession(m_tabs.tabs(), m_tabs.activeTabId());
}
