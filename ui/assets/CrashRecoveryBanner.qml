import bb.cascades 1.4

Container {
    background: Color.create("#7A1F24")
    leftPadding: 14
    rightPadding: 14
    topPadding: 10
    bottomPadding: 10
    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }

    Container {
        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
        Label {
            text: "Motor web interrompido"
            textStyle.color: Color.White
            textStyle.fontWeight: FontWeight.Bold
            textStyle.fontSize: FontSize.Small
        }
        Label {
            text: browserApp.crashMessage
            textStyle.color: Color.create("#FFD6D6")
            textStyle.fontSize: FontSize.XSmall
            multiline: true
        }
    }

    Button {
        text: "Recarregar"
        preferredWidth: 160
        leftMargin: 10
        verticalAlignment: VerticalAlignment.Center
        onClicked: browserApp.restartEngine()
    }
}
