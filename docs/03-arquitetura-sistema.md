# Arquitetura do Sistema — EstagiBrowser (HLD/LLD)

## 1. Visão Geral em Dois Processos Desacoplados

```mermaid
flowchart TB
    subgraph BB10["BlackBerry OS 10.3.3 (QNX 6.5 ARMv7 — Sandbox EstagiBrowser)"]
        UI["Processo 1: Shell Cascades (estagibrowser)<br/>Qt 4.8.6 + QML 720x720 + ForeignWindowControl"]
        CORE["Biblioteca Portavel core/<br/>UrlResolver | TabManager | MemoryGovernor<br/>StorageManager (SQLite WAL) | ContentBlocker | ShortcutController"]
        IPC["Unix Domain Socket<br/>data/ipc/eng.sock (0600, NDJSON)"]
        ENG["Processo 2: Motor Web<br/>content_shell (--single-process) ou content_shell_stub"]
        WIN["libscreen: SCREEN_CHILD_WINDOW<br/>screen_join_window_group(BB10_WINDOW_GROUP)"]

        UI --> CORE
        UI <-->|"NDJSON UTF-8"| IPC
        IPC <-->|"NDJSON UTF-8"| ENG
        UI -.->|"fork() / execv() / waitpid()"| ENG
        ENG --> WIN
        WIN -.->|"Composicao Z-Order < 0"| UI
    end

    OS_HUB["BB10 Navigator / InvokeManager / Clipboard / Notification"] <--> UI
    SHARED["/accounts/1000/shared/downloads/"] <--> ENG
    SHARED <--> UI
    NET["Internet (TLS 1.2/1.3 via BoringSSL + cacert.pem)"] <--> ENG
```

---

## 2. Componentes por Camada

### 2.1 Camada Portável (`core/`)
Escrita em C++ compatível simultaneamente com Linux `x86_64` (GCC/Clang para testes CTest) e QNX 6.5 Dinkumware STL (`armle-v7`):
- **`UrlResolver`:** Classifica entradas da barra de endereços em esquemas completos (`http://`, `https://`, `about:`, `file://`), domínios parciais/IPs/localhost (adicionando `https://` ou `http://` automaticamente) ou termos de pesquisa redirecionados ao buscador configurado (**DuckDuckGo** por padrão).
- **`JsonLite`:** Parser/serializador JSON seguro (sem exceções pesadas, limite de profundidade, escape/decodificação UTF-8 completo para PT-BR).
- **`IpcProtocol` / `IpcTransport`:** Framing NDJSON sobre Unix Domain Socket não bloqueante (`poll()` + bufferização por linha com proteção de 1 MiB).
- **`TabManager` & `MemoryGovernor`:** Estado das abas, proteção de abas em uso/áudio/download, descarte LRU com histerese (`560 / 680 / 520 / 760 MiB`) e leitura de RSS real (`/proc/<pid>/status` no Linux; `devctl(DCMD_PROC_MAPINFO)` no QNX).
- **`StorageManager`:** SQLite 3 em modo `WAL`, inicializado a partir de `docs/05-modelo-dados-sqlite.sql` embutido em build-time via `SchemaSql.hpp`.
- **`ContentBlocker`:** Engine leve de filtragem por domínio/subdomínio com exceções (`@@||...`) e contador de bloqueios.
- **`ShortcutController`:** Máquina de estados de atalhos QWERTY + controle estrito de foco (`pageInputFocused` / `uiInputFocused` / `fullscreenActive`).
- **`DownloadUtil`:** Sanitização de nome de arquivo, detecção de MIME e prevenção de sobrescrita em `/accounts/1000/shared/downloads/`.

### 2.2 Camada de Interface Cascades (`ui/`)
- **`BrowserApp`:** Fachada principal exposta ao QML (`Q_PROPERTY`s, modelos `ArrayDataModel`, ações invocáveis e orquestração entre abas, banco, memória, atalhos e motor).
- **`EngineSupervisor`:** Gerencia o servidor UDS, dispara o processo filho (`chromium/content_shell` com prioridade, ou `content_shell_stub` como fallback nativo BB10), monitora quedas via `QTimer` + `waitpid`, atualiza o `MemoryGovernor` a cada 2 s e coordena recuperação pós-crash (`RNF07`).
- **`ForeignViewportController`:** Vincula o `ForeignWindowControl` em `main.qml` ao grupo de janela da janela principal BB10 (`Application::instance()->mainWindow()->groupId()`), enviando coordenadas e redimensionamentos (`resize(w, h)`) ao motor sempre que as barras retraem/expandem ou o modo tela cheia altera.
- **`PlatformIntegration`:** Integração com `bb::system::Clipboard`, `bb::system::InvokeManager` (`http://`/`https://` recebidos e abertura/compartilhamento de arquivos/links), `bb::platform::Notification` (downloads), `bb::multimedia::MediaKeyWatcher` (volume físico em mídia HTML5) e eventos de ciclo de vida (`thumbnail`, `fullscreen`, `invisible`, `asleep`, `awake`).

### 2.3 Camada do Motor Web (`engine/`)
- **`engine/chromium_qnx/`:** Integração limpa para Chromium 120 QNX (`qnx_screen_foreign_window.{h,cc}` para `SCREEN_CHILD_WINDOW` + fallback EGL → Skia CPU; `qnx_ipc_bridge.{h,cc}` para multi-`WebContents`, foco de edição, Find-in-Page, AdBlock e downloads; `args.gn`, `ld-wrapper.sh` com `ld.lld-17` e `patch-elf.sh`).
- **`engine/stub_bb10/` (`content_shell_stub`):** Binário nativo BB10 `armle-v7` com `libscreen` real (`SCREEN_CHILD_WINDOW`) + UDS NDJSON completo, permitindo testar no aparelho Q5 o ciclo de acoplamento gráfico, foco, abas, downloads e crash recovery independente do binário Chromium completo.
- **`engine/mock/` (`estagibrowser_engine_mock`):** Simulador determinístico em Linux `x86_64` usado pela suíte E2E `ctest`.

---

## 3. Diagramas de Sequência Principais

### 3.1 Inicialização Rápida (< 2s) e Acoplamento `ForeignWindowControl`
```mermaid
sequenceDiagram
    participant Q5 as BB10 Navigator
    participant UI as Cascades Shell (estagibrowser)
    participant ENG as Motor (content_shell / stub)
    participant SCR as QNX Screen (libscreen)

    Q5->>UI: Inicia app (main.cpp -> BrowserApp)
    UI->>UI: Abre SQLite WAL + carrega SpeedDialView.qml (< 1.5s)
    UI->>UI: Cria servidor UDS em data/ipc/eng.sock (0600)
    UI->>ENG: fork() + execv() com BB10_WINDOW_GROUP e BB10_IPC_SOCKET
    ENG->>SCR: screen_create_window_type(SCREEN_CHILD_WINDOW)
    ENG->>SCR: screen_join_window_group(win, BB10_WINDOW_GROUP)
    ENG->>SCR: Define ID_STRING="estagibrowser_viewport" e ZORDER=-1
    ENG->>UI: UDS ready(engine_mode, gpu_mode)
    SCR-->>UI: ForeignWindowControl::windowAttached()
    UI->>ENG: UDS resize(720, viewportHeight) + set_adblock_rules(...)
```

### 3.2 Foco em Campo Editável Web vs Atalhos QWERTY (`RTA06`)
```mermaid
sequenceDiagram
    participant KBD as Teclado Fisico Q5
    participant UI as Cascades + ShortcutController
    participant ENG as Motor Web (Blink)

    KBD->>UI: Tecla 'T' (pageInputFocused == false)
    UI->>ENG: UDS scroll_to / key_event(ScrollTop) -> Rola ao topo
    Note over ENG: Usuario toca em <input type="text"> na pagina
    ENG->>UI: UDS input_focus_changed(true)
    UI->>UI: ShortcutController.setPageInputFocused(true)
    KBD->>UI: Usuario digita "técnico café" (com acentos PT-BR)
    UI->>ENG: Encaminha entrada UTF-8 sem interceptar 'T'/'F'/'C'
    KBD->>UI: Usuario pressiona Esc
    UI->>ENG: UDS focus_state(false) + ShortcutController.setPageInputFocused(false)
```

### 3.3 Recuperação de Falha do Motor (`RNF07`)
```mermaid
sequenceDiagram
    participant UI as EngineSupervisor (Cascades)
    participant ENG as content_shell

    Note over ENG: Processo sofre crash (OOM / SIGSEGV / SIGKILL)
    ENG--xUI: Socket UDS fecha (EOF) / waitpid() retorna status != 0
    UI->>UI: Mantem abas, historico e Speed Dial intactos
    UI->>UI: Exibe CrashRecoveryBanner ("Motor web reinicializavel")
    Note over UI: Usuario toca "Recarregar Aba"
    UI->>ENG: Novo fork()/execv() + tab_create(activeTab) + navigate(lastUrl)
```
