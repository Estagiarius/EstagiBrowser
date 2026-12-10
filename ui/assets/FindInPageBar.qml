import bb.cascades 1.4

Container {
    id: findBarRoot
    background: Color.create("#1E3246")
    leftPadding: 10
    rightPadding: 10
    topPadding: 8
    bottomPadding: 8
    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }

    function focusInput() {
        findField.requestFocus()
    }

    TextField {
        id: findField
        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
        hintText: "Localizar na pagina..."
        input.submitKey: SubmitKey.Search
        input.onSubmitted: browserApp.findInPage(findField.text, true)
        onTextChanging: browserApp.findInPage(text, true)
        onFocusedChanged: browserApp.setUiInputFocused(focused)
        verticalAlignment: VerticalAlignment.Center
    }

    Label {
        text: browserApp.findTotalMatches > 0
              ? (browserApp.findActiveMatch + "/" + browserApp.findTotalMatches)
              : "0/0"
        textStyle.color: Color.White
        textStyle.fontSize: FontSize.Small
        leftMargin: 8
        rightMargin: 8
        verticalAlignment: VerticalAlignment.Center
    }

    Button {
        preferredWidth: 56
        text: "<"
        onClicked: browserApp.findInPage(findField.text, false)
    }

    Button {
        preferredWidth: 56
        text: ">"
        leftMargin: 4
        onClicked: browserApp.findInPage(findField.text, true)
    }

    Button {
        preferredWidth: 64
        text: "Esc"
        leftMargin: 4
        onClicked: browserApp.closeFindInPage()
    }
}
