import bb.cascades 1.4

Container {
    id: speedDialRoot
    background: Color.create("#0E1826")
    leftPadding: 18
    rightPadding: 18
    topPadding: 18
    bottomPadding: 18
    layout: StackLayout {}

    signal openSettingsRequested()
    signal openBookmarksRequested()
    signal openDownloadsRequested()

    Label {
        text: "EstagiBrowser"
        textStyle.fontSize: FontSize.XLarge
        textStyle.fontWeight: FontWeight.Bold
        textStyle.color: Color.create("#00B8F4")
    }

    Label {
        text: "Chromium 120 + Cascades • BlackBerry Q5 (720x720)"
        textStyle.fontSize: FontSize.XSmall
        textStyle.color: Color.create("#8CA0B3")
        bottomMargin: 12
    }

    Container {
        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
        bottomMargin: 14
        TextField {
            id: sdSearchField
            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
            hintText: "Pesquisar no DuckDuckGo ou digitar site..."
            input.submitKey: SubmitKey.Search
            input.onSubmitted: {
                browserApp.navigateToInput(sdSearchField.text)
            }
            onFocusedChanged: browserApp.setUiInputFocused(focused)
        }
        Button {
            text: "Ir"
            preferredWidth: 88
            leftMargin: 8
            onClicked: browserApp.navigateToInput(sdSearchField.text)
        }
    }

    Label {
        text: "Acesso Rapido"
        textStyle.fontSize: FontSize.Medium
        textStyle.fontWeight: FontWeight.Bold
        textStyle.color: Color.White
        bottomMargin: 8
    }

    ListView {
        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
        dataModel: browserApp.speedDialModel
        layout: GridListLayout {
            columnCount: 2
            cellAspectRatio: 2.3
            horizontalCellSpacing: 10
            verticalCellSpacing: 10
        }
        listItemComponents: [
            ListItemComponent {
                type: ""
                Container {
                    background: Color.create("#18293D")
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 10
                    bottomPadding: 10
                    Label {
                        text: ListItemData.title
                        textStyle.color: Color.White
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.fontSize: FontSize.Medium
                    }
                    Label {
                        text: ListItemData.host
                        textStyle.color: Color.create("#6FC3DF")
                        textStyle.fontSize: FontSize.XSmall
                    }
                }
            }
        ]
        onTriggered: {
            var item = dataModel.data(indexPath)
            if (item && item.url) {
                browserApp.navigateToInput(item.url)
            }
        }
    }

    Container {
        topMargin: 10
        topPadding: 8
        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
        Label {
            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
            text: "RAM: " + browserApp.ramUsedMb + "/" + browserApp.ramHardLimitMb + " MB | AdBlock: " + browserApp.adblockBlockedCount + " | Motor: " + browserApp.engineMode
            textStyle.fontSize: FontSize.XXSmall
            textStyle.color: Color.create("#9FB2C5")
            verticalAlignment: VerticalAlignment.Center
        }
    }

    Container {
        topMargin: 8
        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
        Button {
            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
            text: "Favoritos"
            onClicked: speedDialRoot.openBookmarksRequested()
        }
        Button {
            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
            text: "Downloads"
            leftMargin: 6
            onClicked: speedDialRoot.openDownloadsRequested()
        }
        Button {
            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
            text: "Ajustes"
            leftMargin: 6
            onClicked: speedDialRoot.openSettingsRequested()
        }
    }
}
