# Contrato IPC Local (NDJSON sobre Unix Domain Socket) — EstagiBrowser

## 1. Transporte, Segurança e Framing
- **Canal:** Unix Domain Socket (`AF_UNIX`, `SOCK_STREAM`) criado pelo processo Cascades (`estagibrowser`) em `<sandbox>/data/ipc/eng.sock` (ou caminho definido em `BB10_IPC_SOCKET` para testes).
- **Permissões:** `chmod 0600` no socket e `0700` no diretório `data/ipc/`, impedindo acesso por outros apps ou usuários não privilegiados.
- **Formato de Mensagem (*NDJSON*):** Cada mensagem é um objeto JSON UTF-8 serializado em **uma única linha** terminada em `\n` (`0x0A`), com limite máximo de **1 MiB** por linha.
- **Envelope Comum:**
  ```json
  {"type":"<mensagem>","seq":42,"tab_id":1,"payload":{...}}
  ```
  - `type` (*string*): identificador do comando ou evento.
  - `seq` (*int64*, opcional): contador monotônico de sequência.
  - `tab_id` (*int64*, opcional): aba alvo ou origem (`0` para eventos globais).
  - `payload` (*object*): parâmetros específicos da mensagem.

---

## 2. Comandos `Cascades → Motor`

| `type` | Campos em `payload` | Comportamento Esperado |
| :--- | :--- | :--- |
| `hello` | `window_group`, `window_id`, `width`, `height`, `scale_factor`, `desktop_ua_default`, `adblock_enabled` | Handshake inicial informando o `windowGroup`/`ID` do `ForeignWindowControl` e preferências iniciais. |
| `ping` | `ts_ms` | Heartbeat periódico (a cada 2 s) para detecção de travamento/latência. |
| `tab_create` | `url`, `desktop_ua`, `private`, `zoom` | Aloca nova `WebContents` para `tab_id`; se `url` não estiver vazia, inicia navegação. |
| `tab_switch` | `desktop_ua`, `zoom` | Torna a `WebContents` de `tab_id` ativa no compositor/janela e oculta a anterior. |
| `tab_close` | — | Destrói a `WebContents` associada a `tab_id` e libera buffers de página. |
| `tab_discard` | — | Libera a `WebContents` de `tab_id` mantendo URL/título no gerenciador Cascades (`RNF01`). |
| `navigate` | `url` | Navega `tab_id` para `url`. |
| `back` | — | Volta no histórico da sessão de `tab_id`. |
| `forward` | — | Avança no histórico da sessão de `tab_id`. |
| `reload` | `bypass_cache` (*bool*) | Recarrega a página atual de `tab_id`. |
| `stop` | — | Interrompe carregamento em curso de `tab_id`. |
| `set_zoom` | `factor` (*double*, ex. `0.75..2.0`) | Aplica fator de zoom na página de `tab_id`. |
| `find_in_page` | `query`, `forward` (*bool*), `match_case` (*bool*), `find_next` (*bool*) | Inicia ou avança busca textual dentro da página ativa. |
| `find_stop` | — | Encerra realce de busca na página. |
| `set_user_agent` | `desktop` (*bool*) | Alterna User-Agent entre Mobile Q5 (720×720) e Desktop Linux/Chrome 120 na aba. |
| `resize` | `width`, `height` | Redimensiona a `SCREEN_CHILD_WINDOW` e o viewport Blink/Skia conforme retração/expansão das barras. |
| `key_event` | `action` (`press`/`release`), `key` (*int*), `text` (*string*), `modifiers` (*int*), `command` (*string*) | Encaminha comando de rolagem (`scroll_top`, `scroll_bottom`, `page_down`, `page_up`) ou evento de tecla física para a página. |
| `text_input` | `text` (*UTF-8*) | Insere texto composto (incluindo acentos PT-BR/diacríticos do BB10) no campo editável em foco. |
| `focus_state` | `focused` (*bool*) | Sincroniza estado de foco entre UI nativa e motor (`RTA06`). |
| `set_private_mode` | `enabled` (*bool*) | Configura perfil efêmero/incógnito na `WebContents` ou globalmente. |
| `set_adblock_rules` | `enabled` (*bool*), `domains` (*array<string>*), `exceptions` (*array<string>*) | Sincroniza lista leve de domínios bloqueados e exceções com o filtro de rede do motor. |
| `clear_browsing_data` | `cache` (*bool*), `cookies` (*bool*), `storage` (*bool*) | Limpa caches de disco/memória, cookies ou `localStorage` no perfil persistente (`RF09`). |
| `download_action` | `download_id`, `action` (`pause`/`resume`/`cancel`) | Controla download gerenciado pelo motor (`RF08`). |
| `lifecycle_state` | `state` (`foreground`/`background`/`asleep`) | Pausa timers JS, animações CSS e threads de renderização/GPU em *Active Frame* ou tela bloqueada (`RNF02`/`RNF03`). |
| `trim_memory` | `level` (`moderate`/`critical`) | Solicita liberação imediata de caches Blink/Skia e GC do V8 (`RNF01`). |
| `clipboard_paste` | `text` (*UTF-8*) | Entrega conteúdo da *clipboard* nativa do BB10 ao foco atual do motor (`RF12`). |
| `media_volume` | `delta` (*int*, `-1` ou `+1`) | Ajusta volume da mídia HTML5 pelos botões físicos do Q5 (`RF14`). |
| `exit_fullscreen` | — | Sai do modo tela cheia HTML5 sem travar gestos de borda (`RF14`). |

---

## 3. Eventos `Motor → Cascades`

| `type` | Campos em `payload` | Significado |
| :--- | :--- | :--- |
| `ready` | `engine_mode` (`chromium`/`stub`/`mock`), `engine_version`, `gpu_backend` (`egl`/`skia_cpu`), `window_attached` (*bool*), `pid` | Motor inicializado, janela acoplada ao `BB10_WINDOW_GROUP` e pronto para comandos. |
| `pong` | `ts_ms`, `rss_kb`, `live_tabs` | Resposta ao `ping` com consumo de RAM instantâneo do processo filho. |
| `url_changed` | `url`, `is_main_frame` | URL ativa da aba alterada; UI atualiza barra e grava histórico (se não privada). |
| `title_changed` | `title` | Título `<title>` atualizado. |
| `load_progress` | `progress` (`0..100`), `is_loading` (*bool*) | Progresso de carregamento para barra superior e botão Parar/Recarregar (`RF03`). |
| `security_state` | `state` (`secure`/`insecure`/`cert_error`/`neutral`), `host`, `detail` | Estado TLS/HTTPS calculado pela pilha BoringSSL + `cacert.pem` (`RNF06`). |
| `nav_state` | `can_go_back` (*bool*), `can_go_forward` (*bool*) | Atualiza habilitação dos botões Voltar/Avançar. |
| `scroll_changed` | `scroll_y`, `delta_y`, `at_top` (*bool*) | Informa direção da rolagem para retrair ou exibir as barras Cascades (`RNF05`). |
| `input_focus_changed` | `focused` (*bool*), `input_type` (`text`/`password`/`search`/`none`) | Crítico para liberar ou travar atalhos do teclado físico Q5 (`RTA06`). |
| `find_result` | `active_match`, `total_matches` | Resultado incremental de *Find in Page* (`RF06`). |
| `download_requested` | `download_id`, `url`, `filename`, `mime_type`, `total_bytes`, `target_path` | Novo download interceptado pelo motor e salvo em `/accounts/1000/shared/downloads/` (`RF08`). |
| `download_progress` | `download_id`, `received_bytes`, `total_bytes`, `state` | Atualização periódica de progresso (`downloading`/`paused`). |
| `download_finished` | `download_id`, `success` (*bool*), `target_path`, `mime_type`, `error` | Conclusão, falha ou cancelamento; UI notifica e habilita abertura via `InvokeManager`. |
| `context_menu_requested` | `link_url`, `image_url`, `selection_text`, `x`, `y` | Menu de contexto nativo (copiar link, abrir em nova aba, compartilhar). |
| `clipboard_copy` | `text` | Motor solicita gravar seleção na `bb::system::Clipboard` (`RF12`). |
| `fullscreen_changed` | `fullscreen` (*bool*) | Página entrou/saiu de tela cheia HTML5 (`RF14`). |
| `media_state` | `playing` (*bool*), `title`, `has_audio` (*bool*) | Protege aba contra *tab discarding* e ativa controle pelos botões físicos de volume (`RF14`/`RNF01`). |
| `memory_stats` | `rss_kb`, `v8_heap_kb`, `blink_cache_kb`, `live_tabs` | Telemetria de memória para o `MemoryGovernor`. |
| `adblock_hit` | `host`, `url` | Contabiliza requisição bloqueada pela lista em memória (`RF10`). |
| `tab_discarded` | `reason` | Confirma que a `WebContents` de `tab_id` foi descartada. |
| `error` | `code`, `message`, `fatal` (*bool*) | Erro de rede, certificado, EGL fallback ou falha interna no motor. |
