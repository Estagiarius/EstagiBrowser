import bb.cascades 1.4

SceneCover {
    content: Container {
        layout: StackLayout {}
        background: Color.create("#0E1826")
        leftPadding: 18
        rightPadding: 18
        topPadding: 18
        bottomPadding: 18

        Label {
            text: "EstagiBrowser"
            textStyle.fontSize: FontSize.Large
            textStyle.fontWeight: FontWeight.Bold
            textStyle.color: Color.create("#00B8F4")
        }

        Label {
            text: browserApp.currentTitle
            textStyle.fontSize: FontSize.Medium
            textStyle.fontWeight: FontWeight.Bold
            textStyle.color: Color.White
            topMargin: 12
            multiline: true
            autoSize.maxLineCount: 2
        }

        Label {
            text: browserApp.currentHost
            textStyle.fontSize: FontSize.Small
            textStyle.color: Color.create("#8CA0B3")
            topMargin: 4
        }

        Label {
            text: "Abas: " + browserApp.tabCount + " (" + browserApp.liveTabCount + " vivas) • RAM: " + browserApp.ramUsedMb + " MB"
            textStyle.fontSize: FontSize.XSmall
            textStyle.color: Color.create("#CFD8DC")
            topMargin: 16
        }

        Label {
            text: "Motor em espera (economia ativa)"
            textStyle.fontSize: FontSize.XXSmall
            textStyle.color: Color.create("#55C88A")
            topMargin: 8
        }
    }
}
