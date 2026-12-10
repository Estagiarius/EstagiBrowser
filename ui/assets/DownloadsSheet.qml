import bb.cascades 1.4

Sheet {
    id: dlSheetRoot

    Page {
        titleBar: TitleBar {
            title: "Downloads"
            dismissAction: ActionItem {
                title: "Fechar"
                onTriggered: dlSheetRoot.close()
            }
        }

        Container {
            background: Color.create("#0E1826")
            leftPadding: 14
            rightPadding: 14
            topPadding: 12
            bottomPadding: 12
            layout: StackLayout {}

            Label {
                text: "Destino: /accounts/1000/shared/downloads/"
                textStyle.fontSize: FontSize.XSmall
                textStyle.color: Color.create("#8CA0B3")
                bottomMargin: 10
            }

            ListView {
                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                property variant appRef: browserApp
                dataModel: browserApp.downloadsModel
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

                            Label {
                                text: ListItemData.filename
                                textStyle.color: Color.White
                                textStyle.fontWeight: FontWeight.Bold
                                textStyle.fontSize: FontSize.Medium
                            }
                            Label {
                                text: ListItemData.status + " • " + ListItemData.receivedBytes + " / " + ListItemData.totalBytes + " B"
                                textStyle.color: Color.create("#6FC3DF")
                                textStyle.fontSize: FontSize.XSmall
                                bottomMargin: 6
                            }

                            Container {
                                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                                Button {
                                    text: ListItemData.status === "paused" ? "Retomar" : "Pausar"
                                    visible: ListItemData.status === "downloading" || ListItemData.status === "paused"
                                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                    onClicked: {
                                        if (ListItemData.status === "paused") ListItem.view.appRef.resumeDownload(ListItemData.id)
                                        else ListItem.view.appRef.pauseDownload(ListItemData.id)
                                    }
                                }
                                Button {
                                    text: "Cancelar"
                                    visible: ListItemData.status === "downloading" || ListItemData.status === "paused"
                                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                    leftMargin: 4
                                    onClicked: ListItem.view.appRef.cancelDownload(ListItemData.id)
                                }
                                Button {
                                    text: "Abrir"
                                    visible: ListItemData.status === "completed"
                                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                    onClicked: ListItem.view.appRef.openDownload(ListItemData.targetPath, ListItemData.mimeType)
                                }
                                Button {
                                    text: "Compart."
                                    visible: ListItemData.status === "completed"
                                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                    leftMargin: 4
                                    onClicked: ListItem.view.appRef.shareDownload(ListItemData.targetPath, ListItemData.filename)
                                }
                                Button {
                                    text: "X"
                                    preferredWidth: 64
                                    leftMargin: 4
                                    onClicked: ListItem.view.appRef.deleteDownloadEntry(ListItemData.id)
                                }
                            }
                        }
                    }
                ]
            }
        }
    }
}
