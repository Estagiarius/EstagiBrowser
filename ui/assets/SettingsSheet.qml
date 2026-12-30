import bb.cascades 1.4

Sheet {
    id: settingsSheetRoot

    Page {
        titleBar: TitleBar {
            title: "Configuracoes"
            dismissAction: ActionItem {
                title: "Fechar"
                onTriggered: settingsSheetRoot.close()
            }
        }

        ScrollView {
            scrollViewProperties.scrollMode: ScrollMode.Vertical
            Container {
                background: Color.create("#0E1826")
                leftPadding: 16
                rightPadding: 16
                topPadding: 14
                bottomPadding: 20
                layout: StackLayout {}

                // Buscador
                DropDown {
                    title: "Buscador padrao"
                    Option { text: "DuckDuckGo (padrao)"; value: "duckduckgo"; selected: browserApp.searchEngineName === "duckduckgo" }
                    Option { text: "Google"; value: "google"; selected: browserApp.searchEngineName === "google" }
                    Option { text: "Startpage"; value: "startpage"; selected: browserApp.searchEngineName === "startpage" }
                    Option { text: "Bing"; value: "bing"; selected: browserApp.searchEngineName === "bing" }
                    onSelectedOptionChanged: {
                        if (selectedOption) browserApp.setSearchEngine(selectedOption.value, "")
                    }
                }

                // User-Agent padrao & Graficos
                Container {
                    topMargin: 12
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    Label {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Modo Desktop como padrao"
                        textStyle.color: Color.White
                        verticalAlignment: VerticalAlignment.Center
                    }
                    ToggleButton {
                        checked: browserApp.defaultDesktopUa
                        onCheckedChanged: browserApp.setDefaultDesktopUa(checked)
                    }
                }

                Container {
                    topMargin: 10
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    Label {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Ocultar barras ao rolar"
                        textStyle.color: Color.White
                        verticalAlignment: VerticalAlignment.Center
                    }
                    ToggleButton {
                        checked: browserApp.retractBarsOnScroll
                        onCheckedChanged: browserApp.setRetractBarsOnScroll(checked)
                    }
                }

                Container {
                    topMargin: 10
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    Label {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Notificar downloads concluidos"
                        textStyle.color: Color.White
                        verticalAlignment: VerticalAlignment.Center
                    }
                    ToggleButton {
                        checked: browserApp.notifyDownloads
                        onCheckedChanged: browserApp.setNotifyDownloads(checked)
                    }
                }

                DropDown {
                    topMargin: 10
                    title: "Motor grafico (RNF04)"
                    Option { text: "Auto (EGL 1.4 -> Skia CPU)"; value: "auto"; selected: browserApp.graphicsMode === "auto" }
                    Option { text: "Forcar Skia CPU (software)"; value: "software"; selected: browserApp.graphicsMode === "software" }
                    onSelectedOptionChanged: {
                        if (selectedOption) browserApp.setGraphicsMode(selectedOption.value)
                    }
                }

                // Memoria RAM Q5 (RNF01)
                Label {
                    topMargin: 14
                    text: "Teto de RAM (descarte automatico): " + browserApp.ramHardLimitMb + " MB (atual: " + browserApp.ramUsedMb + " MB)"
                    textStyle.color: Color.create("#6FC3DF")
                    textStyle.fontSize: FontSize.Small
                }
                Slider {
                    fromValue: 450
                    toValue: 850
                    value: browserApp.ramHardLimitMb
                    onImmediateValueChanged: browserApp.setRamHardLimitMb(Math.round(immediateValue))
                }

                Label {
                    topMargin: 8
                    text: "Maximo de abas vivas simultaneas: " + browserApp.maxLiveTabs
                    textStyle.color: Color.create("#6FC3DF")
                    textStyle.fontSize: FontSize.Small
                }
                Slider {
                    fromValue: 2
                    toValue: 5
                    value: browserApp.maxLiveTabs
                    onImmediateValueChanged: browserApp.setMaxLiveTabs(Math.round(immediateValue))
                }

                // Bloqueador de Anuncios (RF10)
                Container {
                    topMargin: 14
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    Label {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Bloqueador de anuncios (" + browserApp.adblockBlockedCount + " bloqueados)"
                        textStyle.color: Color.White
                        verticalAlignment: VerticalAlignment.Center
                    }
                    ToggleButton {
                        checked: browserApp.adblockEnabled
                        onCheckedChanged: browserApp.setAdblockEnabled(checked)
                    }
                }

                Container {
                    topMargin: 8
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    TextField {
                        id: ruleField
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        hintText: "Ex: ads.exemplo.com ou @@||ok.com"
                        onFocusedChanged: browserApp.setUiInputFocused(focused)
                    }
                    Button {
                        text: "+ Regra"
                        preferredWidth: 120
                        leftMargin: 6
                        onClicked: {
                            browserApp.addCustomAdblockRule(ruleField.text)
                            ruleField.text = ""
                        }
                    }
                }

                // Limpeza seletiva de privacidade (RF09)
                Label {
                    topMargin: 16
                    text: "Limpeza Seletiva de Privacidade"
                    textStyle.color: Color.White
                    textStyle.fontWeight: FontWeight.Bold
                }
                Container {
                    topMargin: 6
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    Button {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Cache"
                        onClicked: browserApp.clearBrowsingData(true, false, false, false)
                    }
                    Button {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Cookies"
                        leftMargin: 4
                        onClicked: browserApp.clearBrowsingData(false, true, false, false)
                    }
                    Button {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Historico"
                        leftMargin: 4
                        onClicked: browserApp.clearBrowsingData(false, false, true, false)
                    }
                    Button {
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        text: "Tudo"
                        leftMargin: 4
                        onClicked: browserApp.clearBrowsingData(true, true, true, true)
                    }
                }

                // Aviso de arquitetura e seguranca (RNF08)
                Container {
                    topMargin: 18
                    background: Color.create("#18293D")
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 10
                    bottomPadding: 10
                    Label {
                        text: "Seguranca (--single-process / RNF08)"
                        textStyle.color: Color.create("#FFD166")
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.fontSize: FontSize.Small
                    }
                    Label {
                        text: "Motor Chromium 120 em modo --single-process sobre QNX 6.5 executa sem sandbox multiprocesso entre sites. As permissoes do pacote .bar sao restritas ao minimo necessario e o bundle TLS (cacert.pem) e proprio. Modo atual do motor: " + browserApp.engineMode + " (" + browserApp.gpuBackend + ")."
                        textStyle.color: Color.create("#CFD8DC")
                        textStyle.fontSize: FontSize.XSmall
                        multiline: true
                    }
                }
            }
        }
    }
}
