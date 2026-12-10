import bb.cascades 1.4

Sheet {
    id: bhSheetRoot
    property int initialTab: 0

    onOpened: {
        segCtrl.selectedIndex = initialTab
    }

    Page {
        titleBar: TitleBar {
            title: segCtrl.selectedIndex === 0 ? "Favoritos" : "Historico"
            dismissAction: ActionItem {
                title: "Fechar"
                onTriggered: bhSheetRoot.close()
            }
        }

        Container {
            background: Color.create("#0E1826")
            leftPadding: 14
            rightPadding: 14
            topPadding: 10
            bottomPadding: 10
            layout: StackLayout {}

            SegmentedControl {
                id: segCtrl
                bottomMargin: 10
                Option { text: "Favoritos"; value: 0 }
                Option { text: "Historico"; value: 1 }
            }

            // Aba Favoritos
            Container {
                visible: segCtrl.selectedIndex === 0
                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                layout: StackLayout {}

                Container {
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    bottomMargin: 8
                    TextField {
                        id: newFolderField
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        hintText: "Nova pasta de favoritos..."
                        onFocusedChanged: browserApp.setUiInputFocused(focused)
                    }
                    Button {
                        text: "+ Pasta"
                        preferredWidth: 120
                        leftMargin: 6
                        onClicked: {
                            browserApp.createBookmarkFolder(newFolderField.text)
                            newFolderField.text = ""
                        }
                    }
                }

                ListView {
                    preferredHeight: 68
                    layout: StackListLayout { orientation: LayoutOrientation.LeftToRight }
                    dataModel: browserApp.foldersModel
                    bottomMargin: 8
                    listItemComponents: [
                        ListItemComponent {
                            type: ""
                            Container {
                                background: ListItemData.selected ? Color.create("#007EA7") : Color.create("#18293D")
                                leftPadding: 14
                                rightPadding: 14
                                topPadding: 8
                                bottomPadding: 8
                                rightMargin: 8
                                Label {
                                    text: ListItemData.name
                                    textStyle.color: Color.White
                                    textStyle.fontSize: FontSize.Small
                                }
                            }
                        }
                    ]
                    onTriggered: {
                        var item = dataModel.data(indexPath)
                        if (item) browserApp.selectBookmarkFolder(item.id)
                    }
                }

                ListView {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    property variant appRef: browserApp
                    dataModel: browserApp.bookmarksModel
                    listItemComponents: [
                        ListItemComponent {
                            type: ""
                            Container {
                                background: Color.create("#152334")
                                leftPadding: 12
                                rightPadding: 12
                                topPadding: 10
                                bottomPadding: 10
                                bottomMargin: 8
                                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                                Container {
                                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                    Label {
                                        text: ListItemData.title
                                        textStyle.color: Color.White
                                        textStyle.fontWeight: FontWeight.Bold
                                        textStyle.fontSize: FontSize.Medium
                                    }
                                    Label {
                                        text: ListItemData.url
                                        textStyle.color: Color.create("#8CA0B3")
                                        textStyle.fontSize: FontSize.XSmall
                                    }
                                }
                                Button {
                                    text: ListItemData.isPinned ? "Fix*" : "Fixar"
                                    preferredWidth: 94
                                    leftMargin: 6
                                    onClicked: ListItem.view.appRef.setBookmarkPinned(ListItemData.id, !ListItemData.isPinned)
                                }
                                Button {
                                    text: "X"
                                    preferredWidth: 64
                                    leftMargin: 4
                                    onClicked: ListItem.view.appRef.deleteBookmark(ListItemData.id)
                                }
                            }
                        }
                    ]
                    onTriggered: {
                        var item = dataModel.data(indexPath)
                        if (item && item.url) {
                            browserApp.navigateToInput(item.url)
                            bhSheetRoot.close()
                        }
                    }
                }
            }

            // Aba Historico
            Container {
                visible: segCtrl.selectedIndex === 1
                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                layout: StackLayout {}

                Container {
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    bottomMargin: 8
                    TextField {
                        id: histSearchField
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        hintText: "Buscar no historico por titulo ou URL..."
                        onTextChanging: browserApp.searchHistory(text)
                        onFocusedChanged: browserApp.setUiInputFocused(focused)
                    }
                    Button {
                        text: "Limpar"
                        preferredWidth: 110
                        leftMargin: 6
                        onClicked: browserApp.clearHistory()
                    }
                }

                ListView {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    property variant appRef: browserApp
                    dataModel: browserApp.historyModel
                    listItemComponents: [
                        ListItemComponent {
                            type: ""
                            Container {
                                background: Color.create("#152334")
                                leftPadding: 12
                                rightPadding: 12
                                topPadding: 10
                                bottomPadding: 10
                                bottomMargin: 8
                                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                                Container {
                                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                    Label {
                                        text: ListItemData.title !== "" ? ListItemData.title : ListItemData.url
                                        textStyle.color: Color.White
                                        textStyle.fontWeight: FontWeight.Bold
                                        textStyle.fontSize: FontSize.Medium
                                    }
                                    Label {
                                        text: ListItemData.url + " (" + ListItemData.visitCount + "x)"
                                        textStyle.color: Color.create("#8CA0B3")
                                        textStyle.fontSize: FontSize.XSmall
                                    }
                                }
                                Button {
                                    text: "X"
                                    preferredWidth: 64
                                    leftMargin: 6
                                    onClicked: ListItem.view.appRef.deleteHistoryEntry(ListItemData.id)
                                }
                            }
                        }
                    ]
                    onTriggered: {
                        var item = dataModel.data(indexPath)
                        if (item && item.url) {
                            browserApp.navigateToInput(item.url)
                            bhSheetRoot.close()
                        }
                    }
                }
            }
        }
    }
}
