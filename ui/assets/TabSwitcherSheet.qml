import bb.cascades 1.4

Sheet {
    id: tabSheetRoot

    Page {
        titleBar: TitleBar {
            title: "Abas (" + browserApp.tabCount + ")"
            dismissAction: ActionItem {
                title: "Fechar"
                onTriggered: tabSheetRoot.close()
            }
            acceptAction: ActionItem {
                title: "+ Nova"
                onTriggered: {
                    browserApp.createNewTab(false, "")
                    tabSheetRoot.close()
                }
            }
        }

        Container {
            background: Color.create("#0E1826")
            leftPadding: 14
            rightPadding: 14
            topPadding: 12
            bottomPadding: 12
            layout: StackLayout {}

            Container {
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                bottomMargin: 10
                Label {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    text: "RAM: " + browserApp.ramUsedMb + " / " + browserApp.ramHardLimitMb + " MB (vivas: " + browserApp.liveTabCount + "/" + browserApp.maxLiveTabs + ")"
                    textStyle.fontSize: FontSize.Small
                    textStyle.color: Color.create("#6FC3DF")
                    verticalAlignment: VerticalAlignment.Center
                }
                Button {
                    text: "+ Privada"
                    preferredWidth: 160
                    onClicked: {
                        browserApp.createNewTab(true, "")
                        tabSheetRoot.close()
                    }
                }
            }

            ListView {
                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                property variant appRef: browserApp
                property variant sheetRef: tabSheetRoot
                dataModel: browserApp.tabsModel
                listItemComponents: [
                    ListItemComponent {
                        type: ""
                        Container {
                            background: ListItemData.isActive ? Color.create("#1C3A57") : Color.create("#152334")
                            leftPadding: 12
                            rightPadding: 12
                            topPadding: 10
                            bottomPadding: 10
                            bottomMargin: 8
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }

                            Container {
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                Label {
                                    text: (ListItemData.isPrivate ? "[Privada] " : "") + ListItemData.title
                                    textStyle.color: Color.White
                                    textStyle.fontWeight: FontWeight.Bold
                                    textStyle.fontSize: FontSize.Medium
                                }
                                Label {
                                    text: ListItemData.statusLabel + " • " + ListItemData.url
                                    textStyle.color: Color.create("#8CA0B3")
                                    textStyle.fontSize: FontSize.XSmall
                                }
                            }

                            Button {
                                text: "Susp."
                                visible: !ListItemData.isActive && !ListItemData.isDiscarded && !ListItemData.isSpeedDial
                                preferredWidth: 96
                                leftMargin: 6
                                onClicked: ListItem.view.appRef.discardTab(ListItemData.id)
                            }

                            Button {
                                text: "X"
                                preferredWidth: 64
                                leftMargin: 6
                                onClicked: ListItem.view.appRef.closeTab(ListItemData.id)
                            }
                        }
                    }
                ]
                onTriggered: {
                    var item = dataModel.data(indexPath)
                    if (item) {
                        browserApp.switchToTab(item.id)
                        tabSheetRoot.close()
                    }
                }
            }
        }
    }
}
