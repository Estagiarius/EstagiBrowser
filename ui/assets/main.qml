import bb.cascades 1.4
import QtQuick 1.0

Page {
    id: rootPage

    property bool showMoreMenu: false
    property string toastBannerText: ""
    property bool toastBannerVisible: false

    Timer {
        id: toastTimer
        interval: 2600
        repeat: false
        onTriggered: rootPage.toastBannerVisible = false
    }

    function showToast(msg) {
        toastBannerText = msg
        toastBannerVisible = true
        toastTimer.restart()
    }

    onCreationCompleted: {
        browserApp.focusAddressBarRequested.connect(function() {
            urlField.requestFocus()
        })
        browserApp.openFindRequested.connect(function() {
            findBar.focusInput()
        })
        browserApp.openTabsRequested.connect(function() {
            browserApp.setSheetOpen(true)
            tabsSheet.open()
        })
        browserApp.openBookmarksRequested.connect(function() {
            bookmarksSheet.initialTab = 0
            browserApp.setSheetOpen(true)
            bookmarksSheet.open()
        })
        browserApp.openHistoryRequested.connect(function() {
            bookmarksSheet.initialTab = 1
            browserApp.setSheetOpen(true)
            bookmarksSheet.open()
        })
        browserApp.openDownloadsRequested.connect(function() {
            browserApp.setSheetOpen(true)
            downloadsSheet.open()
        })
        browserApp.toastMessage.connect(function(msg) {
            rootPage.showToast(msg)
        })
    }

    Container {
        layout: DockLayout {}
        background: Color.create("#0E1826")
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill

        Container {
            layout: StackLayout {}
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill

            // Barra superior retratil (84 px quando visivel)
            Container {
                id: topBar
                visible: !browserApp.barsHidden && !browserApp.isFullscreen
                preferredHeight: 84
                background: Color.create("#142233")
                leftPadding: 10
                rightPadding: 10
                topPadding: 8
                bottomPadding: 8
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }

                // Indicador de seguranca HTTPS / Privado
                Button {
                    preferredWidth: 58
                    preferredHeight: 64
                    text: browserApp.isPrivateTab ? "P" :
                          (browserApp.securityState === "secure" ? "TLS" :
                          (browserApp.securityState === "cert_error" ? "!" : "i"))
                    onClicked: {
                        rootPage.showToast(browserApp.securityDetail !== "" ? browserApp.securityDetail : ("Estado: " + browserApp.securityState))
                    }
                    verticalAlignment: VerticalAlignment.Center
                }

                TextField {
                    id: urlField
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    hintText: "Buscar no DuckDuckGo ou URL..."
                    text: browserApp.currentUrl
                    inputMode: TextFieldInputMode.Url
                    input.submitKey: SubmitKey.Go
                    input.onSubmitted: {
                        browserApp.navigateToInput(urlField.text)
                        webViewport.requestFocus()
                    }
                    onFocusedChanged: {
                        browserApp.setUiInputFocused(focused)
                    }
                    verticalAlignment: VerticalAlignment.Center
                    leftMargin: 6
                    rightMargin: 6
                }

                Button {
                    preferredWidth: 60
                    preferredHeight: 64
                    text: browserApp.isLoading ? "X" : "R"
                    onClicked: {
                        if (browserApp.isLoading) browserApp.stopLoading()
                        else browserApp.reload(false)
                    }
                    verticalAlignment: VerticalAlignment.Center
                }

                Button {
                    preferredWidth: 64
                    preferredHeight: 64
                    text: "[" + browserApp.tabCount + "]"
                    leftMargin: 4
                    onClicked: {
                        browserApp.setSheetOpen(true)
                        tabsSheet.open()
                    }
                    verticalAlignment: VerticalAlignment.Center
                }
            }

            // Barra de progresso fina (4 px)
            ProgressIndicator {
                visible: browserApp.isLoading && !browserApp.isSpeedDial
                fromValue: 0
                toValue: 100
                value: browserApp.loadProgress
                preferredHeight: 6
                horizontalAlignment: HorizontalAlignment.Fill
            }

            // Area central: Viewport ForeignWindowControl + overlays
            Container {
                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                layout: DockLayout {}
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill

                ForeignWindowControl {
                    id: webViewport
                    objectName: "webViewport"
                    visible: !browserApp.isSpeedDial && boundToWindow
                    updatedProperties: WindowProperty.Size | WindowProperty.Position | WindowProperty.Visible
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    attachedObjects: [
                        LayoutUpdateHandler {
                            onLayoutFrameChanged: {
                                if (layoutFrame.width > 0 && layoutFrame.height > 0) {
                                    viewportCtrl.updateViewportSize(Math.round(layoutFrame.width), Math.round(layoutFrame.height))
                                }
                            }
                        }
                    ]
                }

                // Speed Dial nativo (tela inicial instantanea < 2s)
                SpeedDialView {
                    visible: browserApp.isSpeedDial
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    onOpenSettingsRequested: {
                        browserApp.setSheetOpen(true)
                        settingsSheet.open()
                    }
                    onOpenBookmarksRequested: {
                        bookmarksSheet.initialTab = 0
                        browserApp.setSheetOpen(true)
                        bookmarksSheet.open()
                    }
                    onOpenDownloadsRequested: {
                        browserApp.setSheetOpen(true)
                        downloadsSheet.open()
                    }
                }

                // Barra Find in Page no topo do viewport
                FindInPageBar {
                    id: findBar
                    visible: browserApp.findBarVisible && !browserApp.isSpeedDial
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Top
                }

                // Banner de recuperacao caso o motor Chromium/Stub caia (RNF07)
                CrashRecoveryBanner {
                    visible: browserApp.engineCrashed && !browserApp.isSpeedDial
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Bottom
                }
            }

            // Barra inferior retratil (76 px)
            Container {
                id: bottomBar
                visible: !browserApp.barsHidden && !browserApp.isFullscreen
                preferredHeight: 76
                background: Color.create("#142233")
                leftPadding: 8
                rightPadding: 8
                topPadding: 6
                bottomPadding: 6
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }

                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: "<"
                    enabled: browserApp.canGoBack && !browserApp.isSpeedDial
                    onClicked: browserApp.goBack()
                }
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: ">"
                    enabled: browserApp.canGoForward && !browserApp.isSpeedDial
                    onClicked: browserApp.goForward()
                    leftMargin: 4
                }
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: "Inicio"
                    onClicked: browserApp.goHomeSpeedDial()
                    leftMargin: 4
                }
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: browserApp.currentBookmarked ? "Fav*" : "+Fav"
                    enabled: !browserApp.isSpeedDial
                    onClicked: browserApp.toggleCurrentBookmark()
                    leftMargin: 4
                }
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: "Menu"
                    onClicked: rootPage.showMoreMenu = !rootPage.showMoreMenu
                    leftMargin: 4
                }
            }
        }

        // Menu rapido sobreposto
        Container {
            visible: rootPage.showMoreMenu
            horizontalAlignment: HorizontalAlignment.Right
            verticalAlignment: VerticalAlignment.Bottom
            bottomMargin: 82
            rightMargin: 10
            preferredWidth: 340
            background: Color.create("#1B2D42")
            topPadding: 10
            bottomPadding: 10
            leftPadding: 12
            rightPadding: 12

            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: browserApp.isDesktopMode ? "User-Agent: Desktop (ativo)" : "User-Agent: Mobile Q5"
                onClicked: { browserApp.toggleDesktopMode(); rootPage.showMoreMenu = false }
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: "Nova Aba Privada"
                topMargin: 6
                onClicked: { browserApp.createNewTab(true, ""); rootPage.showMoreMenu = false }
            }
            Container {
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                topMargin: 6
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: "Zoom -"
                    onClicked: browserApp.zoomOut()
                }
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: browserApp.zoomPercent + "%"
                    leftMargin: 4
                    onClicked: browserApp.zoomReset()
                }
                Button {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: "Zoom +"
                    leftMargin: 4
                    onClicked: browserApp.zoomIn()
                }
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: "Buscar na Pagina (F)"
                topMargin: 6
                enabled: !browserApp.isSpeedDial
                onClicked: { rootPage.showMoreMenu = false; browserApp.openFindInPage() }
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: "Copiar URL / Compartilhar"
                topMargin: 6
                enabled: !browserApp.isSpeedDial
                onClicked: {
                    browserApp.copyCurrentUrl()
                    browserApp.shareCurrentPage()
                    rootPage.showMoreMenu = false
                }
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: "Favoritos e Historico"
                topMargin: 6
                onClicked: {
                    rootPage.showMoreMenu = false
                    bookmarksSheet.initialTab = 0
                    browserApp.setSheetOpen(true)
                    bookmarksSheet.open()
                }
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: "Downloads"
                topMargin: 6
                onClicked: {
                    rootPage.showMoreMenu = false
                    browserApp.setSheetOpen(true)
                    downloadsSheet.open()
                }
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: "Configuracoes e Privacidade"
                topMargin: 6
                onClicked: {
                    rootPage.showMoreMenu = false
                    browserApp.setSheetOpen(true)
                    settingsSheet.open()
                }
            }
        }

        // Botao discreto para restaurar barras quando ocultas
        Button {
            visible: browserApp.barsHidden || browserApp.isFullscreen
            horizontalAlignment: HorizontalAlignment.Right
            verticalAlignment: VerticalAlignment.Bottom
            bottomMargin: 12
            rightMargin: 12
            preferredWidth: 110
            text: browserApp.isFullscreen ? "Sair Full" : "Barras"
            onClicked: {
                if (browserApp.isFullscreen) browserApp.exitFullscreen()
                else browserApp.setBarsHidden(false)
            }
        }

        // Toast leve no topo
        Container {
            visible: rootPage.toastBannerVisible
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Top
            topMargin: 92
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            background: Color.create("#007EA7")
            Label {
                text: rootPage.toastBannerText
                textStyle.color: Color.White
                textStyle.fontSize: FontSize.Small
                multiline: true
            }
        }
    }

    attachedObjects: [
        TabSwitcherSheet {
            id: tabsSheet
            onClosed: browserApp.setSheetOpen(false)
        },
        BookmarksHistorySheet {
            id: bookmarksSheet
            onClosed: browserApp.setSheetOpen(false)
        },
        DownloadsSheet {
            id: downloadsSheet
            onClosed: browserApp.setSheetOpen(false)
        },
        SettingsSheet {
            id: settingsSheet
            onClosed: browserApp.setSheetOpen(false)
        }
    ]
}
