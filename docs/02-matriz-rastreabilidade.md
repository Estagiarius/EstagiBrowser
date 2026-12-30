# Matriz de Rastreabilidade — EstagiBrowser v1.0

Este documento mapeia cada requisito funcional (`RF`), não funcional (`RNF`), técnico/arquitetural (`RTA`) e critério de aceite MVP até seus módulos de implementação e casos de verificação.

---

## 1. Requisitos Funcionais (`RF01`–`RF14`)

| ID | Requisito | ADR / Regra | Módulos Responsáveis | Verificação Automatizada / Hardware |
| :--- | :--- | :--- | :--- | :--- |
| **RF01** | Carregamento de URLs e busca | ADR-004 | `core/UrlResolver`, `ui/BrowserApp`, `ui/assets/main.qml`, `ui/assets/SpeedDialView.qml` | `test_url_resolver`, `test_ipc_e2e_supervisor`, `TC-Q5-02` |
| **RF02** | Controles básicos de navegação | ADR-001, ADR-002 | `core/IpcProtocol`, `ui/BrowserApp`, `engine/chromium_qnx/qnx_ipc_bridge`, `ui/assets/main.qml` | `test_json_ipc_protocol`, `test_ipc_e2e_supervisor`, `TC-Q5-03` |
| **RF03** | Indicadores de estado da página | ADR-002 | `core/TabManager`, `ui/BrowserApp`, `ui/assets/main.qml` | `test_json_ipc_protocol`, `test_ipc_e2e_supervisor`, `TC-Q5-03` |
| **RF04** | Gestão de múltiplas abas e *tab discarding* | ADR-003 | `core/TabManager`, `core/MemoryGovernor`, `ui/BrowserApp`, `ui/assets/TabSwitcherSheet.qml` | `test_tab_memory_governor`, `test_ipc_e2e_supervisor`, `TC-Q5-08` |
| **RF05** | Alternância de User-Agent (Mobile/Desktop) | ADR-001 | `core/TabManager`, `core/IpcProtocol`, `ui/BrowserApp`, `ui/assets/SettingsSheet.qml` | `test_tab_memory_governor`, `test_ipc_e2e_supervisor`, `TC-Q5-09` |
| **RF06** | Busca na página (*Find in Page*) e Zoom | ADR-002 | `core/TabManager`, `core/IpcProtocol`, `ui/assets/FindInPageBar.qml` | `test_json_ipc_protocol`, `test_ipc_e2e_supervisor`, `TC-Q5-10` |
| **RF07** | Favoritos (pastas) e histórico local em SQLite | ADR-004 | `core/StorageManager`, `docs/05-modelo-dados-sqlite.sql`, `ui/assets/BookmarksHistorySheet.qml` | `test_storage_manager`, `TC-Q5-11` |
| **RF08** | Gerenciador de downloads (`/accounts/1000/shared/downloads/` + Invoke) | ADR-005 | `core/DownloadUtil`, `core/StorageManager`, `ui/PlatformIntegration`, `ui/assets/DownloadsSheet.qml`, `engine/chromium_qnx/qnx_ipc_bridge` | `test_storage_manager`, `test_ipc_e2e_supervisor`, `TC-Q5-12` |
| **RF09** | Sessão, cookies, limpeza seletiva e navegação privada | ADR-005 | `core/StorageManager`, `core/TabManager`, `ui/BrowserApp`, `ui/assets/SettingsSheet.qml` | `test_storage_manager`, `test_ipc_e2e_supervisor`, `TC-Q5-13` |
| **RF10** | Bloqueio de conteúdo leve (anúncios/rastreadores) | ADR-008 | `core/ContentBlocker`, `assets/adblock/default_blocklist.txt`, `engine/chromium_qnx/qnx_ipc_bridge` | `test_content_blocker`, `test_ipc_e2e_supervisor`, `TC-Q5-14` |
| **RF11** | Atalhos de teclado físico QWERTY sem conflito em campos | ADR-006 | `core/ShortcutController`, `ui/BrowserApp`, `ui/assets/main.qml` | `test_shortcut_controller`, `test_ipc_e2e_supervisor`, `TC-Q5-06` |
| **RF12** | Área de transferência (`Clipboard`) e compartilhamento | — | `ui/PlatformIntegration`, `core/IpcProtocol`, `ui/assets/main.qml` | `test_json_ipc_protocol`, `TC-Q5-07` |
| **RF13** | Registro como navegador de invocação (`http://` / `https://`) | ADR-009 | `bar-descriptor.xml.in`, `ui/PlatformIntegration`, `ui/BrowserApp` | `package-bar.sh` (`unzip -l`), `TC-Q5-15` |
| **RF14** | Controle de mídia (volume físico) e tela cheia sem travar gestos | — | `ui/PlatformIntegration`, `ui/ForeignViewportController`, `ui/assets/main.qml` | `test_json_ipc_protocol`, `TC-Q5-05` |

---

## 2. Requisitos Não Funcionais (`RNF01`–`RNF08`)

| ID | Categoria | Implementação / Mecanismo | Verificação |
| :--- | :--- | :--- | :--- |
| **RNF01** | Uso de RAM (2 GB Q5) | `core/MemoryGovernor` (`soft=560`, `hard=680`, `hysteresis=520`, `emergency=760`, `max_live_tabs=3`), `readProcessRssKb`, V8 `--max-old-space-size=192`, SQLite `cache_size=-2048` | `test_tab_memory_governor`, `TC-Q5-08` |
| **RNF02** | Desempenho e CPU em *idle* | `PlatformIntegration` monitora `thumbnail()` / `invisible()` → IPC `lifecycle_state("background")` + `ActiveFrame.qml` | `test_json_ipc_protocol`, `TC-Q5-04` |
| **RNF03** | Eficiência energética | Monitoramento `asleep()` / `awake()` em `PlatformIntegration` → suspensão de renderização/GPU no motor | `test_json_ipc_protocol`, `TC-Q5-04` |
| **RNF04** | Compatibilidade gráfica (GLES 2.0 / EGL 1.4 + fallback Skia CPU) | `qnx_screen_foreign_window.{h,cc}` + flag `--disable-gpu` configurável/automática em `EngineSupervisor` | `TC-Q5-01`, `TC-Q5-04` |
| **RNF05** | UI 720×720 (1:1) com barras retráteis | `ui/assets/main.qml`, `SpeedDialView.qml`, `ForeignViewportController`, `scroll_changed` | `TC-Q5-01`, `TC-Q5-05` |
| **RNF06** | Segurança TLS 1.2 / 1.3 + CA bundle próprio | `assets/certs/cacert.pem`, BoringSSL no Chromium 120, env `SSL_CERT_FILE` e `QNX_CA_BUNDLE` em `bar-descriptor.xml.in` | `package-bar.sh` (`unzip -l`), `TC-Q5-03` |
| **RNF07** | Tolerância a falhas (crash do motor não derruba UI) | `EngineSupervisor` (`waitpid(WNOHANG)`, detecção EOF UDS) + `CrashRecoveryBanner.qml` com reinício em 1 toque | `test_ipc_e2e_supervisor` (`SIGKILL`), `TC-Q5-08` |
| **RNF08** | Documentação de risco `--single-process` e menor privilégio | ADR-009 em [01-escopo-e-decisoes.md](01-escopo-e-decisoes.md), aviso em `SettingsSheet.qml`, permissões restritas em `bar-descriptor.xml.in` | Inspeção de `bar-descriptor.xml` e `SettingsSheet.qml` |

---

## 3. Requisitos Técnicos e de Build (`RTA01`–`RTA08`)

| ID | Requisito | Artefatos |
| :--- | :--- | :--- |
| **RTA01** | Host Linux x86_64 + Clang/LLD 17 + BB10 SDK Docker | `docker/Dockerfile.bb10`, `docker/Dockerfile.chromium-qnx`, `scripts/build-bb10.sh`, `scripts/build-chromium-qnx.sh` |
| **RTA02** | Base Chromium 120 + patches QNX (`target_os="qnx"`, `target_cpu="arm"`) | `engine/chromium_qnx/build/args.gn`, `engine/chromium_qnx/patches/`, `scripts/build-chromium-qnx.sh` |
| **RTA03** | Wrapper `ld.lld-17` + `patchelf` (`ldqnx.so.2`) + `app/native/lib/` | `engine/chromium_qnx/build/ld-wrapper.sh`, `engine/chromium_qnx/build/patch-elf.sh`, `bar-descriptor.xml.in` |
| **RTA04** | Acoplamento `ForeignWindowControl` ↔ `SCREEN_CHILD_WINDOW` | `ui/ForeignViewportController.{hpp,cpp}`, `engine/chromium_qnx/src/ui/ozone/platform/qnx_screen/`, `engine/stub_bb10/` |
| **RTA05** | Protocolo IPC bidirecional local | [04-contrato-ipc.md](04-contrato-ipc.md), `core/IpcProtocol`, `core/IpcTransport`, `engine/mock/`, `engine/chromium_qnx/` |
| **RTA06** | Sincronização de foco de teclado para campos editáveis | `input_focus_changed` em `core/IpcProtocol`, `core/ShortcutController`, `engine/chromium_qnx/qnx_ipc_bridge` |
| **RTA07** | Manifesto `bar-descriptor.xml` com ativos, env e permissões mínimas | `bar-descriptor.xml.in`, `bar-descriptor.xml`, `scripts/package-bar.sh` |
| **RTA08** | Empacotamento `.bar` não assinado (`-devMode`) | `scripts/package-bar.sh` (`blackberry-nativepackager -devMode`) |

---

## 4. Critérios de Aceitação MVP (1 a 5)

| Critério MVP | Caso de Teste | Evidência Requerida |
| :--- | :--- | :--- |
| **CA-01:** Instalação `.bar` sem erros e abertura da UI Cascades em <= 5s | `TC-Q5-01` | Speed Dial nativo visível em < 2s; `.bar` verificado no sideload |
| **CA-02:** Acoplamento 720×720 no `ForeignWindowControl` sem recortes ou travamento de gestos | `TC-Q5-05` | `content_shell_stub` / `content_shell` posicionado no viewport, gestos de borda do BB10 funcionais |
| **CA-03:** Sites modernos HTTPS (TLS 1.2/1.3) com JS e renderização legível | `TC-Q5-03` | Cadeado TLS válido usando `cacert.pem` empacotado |
| **CA-04:** Alternância teclado QWERTY digitação vs atalhos com suporte PT-BR | `TC-Q5-06` | `test_shortcut_controller` + digitação acentuada PT-BR em `<input>` web |
| **CA-05:** Sustentação de 2–3 abas + mídia HTML5 básica sem OOM e recuperação de crash | `TC-Q5-08` | `test_tab_memory_governor` + `test_ipc_e2e_supervisor` (`SIGKILL`) + teste Q5 |
