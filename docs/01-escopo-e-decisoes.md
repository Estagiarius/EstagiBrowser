# Escopo v1.0, Decisões Arquiteturais (ADRs) e Orçamento de Hardware — EstagiBrowser

Este documento congela o escopo da versão 1.0 (**Gate 1**) e registra as Decisões Arquiteturais (*Architecture Decision Records* — ADRs) para o **EstagiBrowser (`com.estagiarius.estagibrowser`)** no **BlackBerry Q5 (10.3.3, ARMv7, 2 GB RAM, 720×720 px)**.

---

## 1. Escopo Congelado da Versão 1.0

### 1.1 Requisitos Cobertos
- **Funcionais (`RF01`–`RF14`):** Barra inteligente URL/busca (DuckDuckGo padrão), controles de navegação, progresso/título/URL/estado HTTPS, múltiplas abas com *tab discarding*, alternância Mobile/Desktop UA, busca na página + zoom, favoritos com pastas + histórico em SQLite com busca rápida, gerenciador de downloads em `/accounts/1000/shared/downloads/` com abertura via *Invoke Framework*, cookies/`localStorage`/cache em `data/` com limpeza seletiva e navegação privada, bloqueio leve de anúncios/rastreadores, atalhos QWERTY com sincronização de foco, clipboard + compartilhamento, registro de invocação `http://`/`https://`, controles de mídia/volume e tela cheia.
- **Não Funcionais (`RNF01`–`RNF08`):** Orçamento estrito dentro de 2 GB RAM, economia de CPU em *idle* e *Active Frame*, suspensão de GPU/threads em segundo plano/tela bloqueada, compatibilidade OpenGL ES 2.0 / EGL 1.4 com fallback Skia CPU, UI nativa 720×720 (1:1) com barras retráteis, TLS 1.2/1.3 via BoringSSL + CA bundle empacotado, tolerância a falhas com sobrevivência do shell Cascades ao crash do motor, e documentação explícita da ausência de *sandbox* multiprocesso (`--single-process`).
- **Técnicos e Build (`RTA01`–`RTA08`):** Cross-compile Linux `x86_64`, patches QNX para Chromium 120 (`target_os="qnx"`, `target_cpu="arm"`), linkagem `ld.lld-17` + `patchelf` (`ldqnx.so.2`), acoplamento `ForeignWindowControl` via `libscreen`, protocolo IPC bidirecional local, sincronização de foco de teclado para campos editáveis e empacotamento `.bar` não assinado via `blackberry-nativepackager -devMode`.

### 1.2 Limitações Explícitas Fora de Escopo (v1.0)
1. **Sem Widevine DRM (CDM proprietário):** Serviços com DRM obrigatório (Netflix, Prime Video, Disney+) não reproduzem vídeo protegido.
2. **Sem WebAuthn / Passkeys nativos, WebGPU ou Web Bluetooth:** APIs ausentes no kernel/serviços do BlackBerry 10.3.3 (QNX 6.5).
3. **Sem isolamento de processo por origem (*Site Isolation*):** Obrigatório operar com `--single-process` no Chromium 120 devido às limitações de modelo de processo/sandbox no QNX 6.5 (`RNF08`).
4. **Limitação natural de CPU:** Aplicações web SPA excessivamente pesadas têm desempenho limitado pelo processador dual-core ARMv7 de 1,2 GHz.

---

## 2. Registro de Decisões Arquiteturais (ADRs)

### ADR-001 — Arquitetura Dual-Processo Desacoplada (`estagibrowser` + `content_shell --single-process`)
- **Decisão:** O processo principal do `.bar` é o aplicativo nativo **Cascades (`estagibrowser`)** em C++ / Qt 4.8.6 / QML, que supervisiona via `fork`/`execv` um processo filho único **Chromium 120 (`content_shell --single-process`)** contendo múltiplas instâncias `WebContents` (uma por aba ativa em memória).
- **Justificativa:** Isola falhas do motor Web/Blink/V8 para que um OOM ou `SIGSEGV` em página web não feche a interface nativa (`RNF07`), além de evitar a duplicação de processos de renderização que esgotaria os 2 GB de RAM do Q5.

### ADR-002 — Canal IPC Local sobre Unix Domain Socket + NDJSON
- **Decisão:** Comunicação bidirecional via **Unix Domain Socket (`AF_UNIX`, `SOCK_STREAM`)** em `<sandbox>/data/ipc/eng.sock` (permissão `0600`), usando mensagens JSON delimitadas por quebra de linha (`\n`, *NDJSON*, limite máximo de 1 MiB por quadro).
- **Justificativa:** Ao contrário de `stdin`/`stdout` (pipes anônimos), o UDS não sofre corrupção com mensagens de debug/log escritas por bibliotecas C/C++ em `stdout`/`stderr`, detecta desconexão imediata via `EOF`/`POLLHUP` e permite reconexão limpa caso o processo filho seja reiniciado.

### ADR-003 — Orçamento Matemático de RAM no BlackBerry Q5 (2 GB Físicos) e Política de Histerese (`RNF01`)
O BlackBerry Q5 possui **2.048 MiB** de memória RAM física compartilhada entre CPU, GPU Adreno 225, kernel QNX e serviços do sistema operacional BlackBerry 10.3.3:

| Camada / Componente | Consumo Típico (MiB) | Observações Técnicas |
| :--- | :---: | :--- |
| Kernel QNX 6.5 + *framebuffer* + GPU Adreno 225 (`screen`) | ~300 MiB | Reservado em hardware/kernel |
| Serviços BB10 nativos (Navigator, Hub, PIM, telefonia, UI sistêmica) | ~480–520 MiB | Sempre residentes |
| Runtime Android BB10 (quando ativo em paralelo) | 0–220 MiB | Opcional dependendo do uso do usuário |
| Margem de segurança anti-thrashing / Low Memory Killer (LMK) do QNX | ~300 MiB | Evita que o SO mate o app principal |
| **Teto físico disponível para o EstagiBrowser combinado** | **~708–928 MiB** | Média segura: **~760 MiB absoluto / 680 MiB operacional** |

Decomposição interna do EstagiBrowser (processo Cascades + processo Chromium 120):

| Subsistema EstagiBrowser | Consumo Base (MiB) | Controles Aplicados |
| :--- | :---: | :--- |
| Shell Cascades (`estagibrowser` Qt 4.8 + QML + SQLite WAL + AdBlock) | 45–75 MiB | `PRAGMA cache_size=-2048` (2 MiB); listas em `std::set` leve (~3 MiB) |
| Motor Chromium 120 base (`--single-process`, Blink/V8/BoringSSL/ICU) | 140–190 MiB | `--js-flags=--max-old-space-size=192 --optimize-for-size`, `--disk-cache-size=67108864` |
| Custo incremental por aba viva renderizada em 720×720 (`WebContents`) | 95–150 MiB | Tile cache limitado; timers congelados em segundo plano |

Com base na equação:
$$\text{RSS}_{\text{combinado}} \approx \text{RSS}_{\text{UI}}(60) + \text{RSS}_{\text{Base}}(165) + N_{\text{abas}} \times 135\text{ MiB}$$
- Para $N = 2$ abas vivas: $\approx 495\text{ MiB}$ (confortável).
- Para $N = 3$ abas vivas: $\approx 630\text{ MiB}$ (pico operacional saudável).
- Para $N = 4$ abas vivas: $\approx 765\text{ MiB}$ (entra em zona de risco no Q5).

**Política Calibrada com Histerese (para evitar *thrashing* de descarte/recarga):**
1. **Limite Máximo de Abas Vivas Simultâneas:** **`max_live_tabs = 3`** (configurável `2..5`). Ao abrir ou restaurar uma 4ª aba, a aba em segundo plano menos recentemente usada (LRU) — que não esteja reproduzindo áudio/vídeo nem com download ativo — é descartada imediatamente.
2. **Patamar Suave (`soft_limit_mb = 560` MiB):** Dispara comando IPC `trim_memory("moderate")` para enxugar caches de imagem/fonte decodificados do Blink/Skia e rodar GC do V8, sem descartar abas.
3. **Patamar Rígido (`hard_limit_mb = 680` MiB, configurável `450..850` MiB):** Descarta abas em segundo plano por ordem LRU (preservando aba ativa, abas com mídia tocando ou download em progresso) até que o RSS combinado caia abaixo da **meta de histerese `hysteresis_target_mb = 520` MiB** (banda morta de 160 MiB), além de enviar `trim_memory("moderate")`.
4. **Patamar de Emergência (`emergency_limit_mb = 760` MiB):** Descarta **todas** as abas não ativas e envia `trim_memory("critical")` para evitar encerramento por OOM pelo kernel QNX.

### ADR-004 — Buscador Padrão DuckDuckGo e Tela Inicial Speed Dial Nativa (`RF01`, `RF02`, Critério 1)
- **Decisão:**
  - Buscador padrão configurado para **DuckDuckGo** (`https://duckduckgo.com/?q={query}`), com opções configuráveis para Google, Startpage, Bing ou URL personalizada com `{query}`.
  - Tela inicial padrão implementada como **Speed Dial Nativo em QML/Cascades** (`SpeedDialView.qml`), exibindo grade 3×3 de sites fixados pelo usuário + caixa de busca imediata.
- **Justificativa:** Páginas nativas em Cascades abrem em menos de 1,5 segundo (atendendo ao Critério 1 de <= 5s mesmo antes da inicialização fria do V8/Blink) e consomem zero MB extras no Chromium enquanto o usuário escolhe um favorito ou digita uma busca.

### ADR-005 — Fluxo de Downloads Conveniente no Q5 (`RF08`)
- **Decisão:** Modelo híbrido com foco em usabilidade móvel:
  1. Interceptação primária dentro do motor Chromium (`DownloadManagerDelegate` no `content_shell`), preservando automaticamente **cookies de sessão, cabeçalhos `Authorization` e `Referer`** em sites autenticados.
  2. Gravação direta na pasta compartilhada pública do BB10 **`/accounts/1000/shared/downloads/`** utilizando arquivo temporário `<nome>.part` e renomeação atômica após conclusão (com resolução automática de conflito de nomes: `arquivo (1).pdf`).
  3. Transmissão em tempo real via IPC (`download_requested` → `download_progress` → `download_finished`) para a camada Cascades, que persiste o histórico no SQLite, permite **Pausar / Retomar / Cancelar** com um toque, exibe notificação nativa BB10 (`bb::platform::Notification`, opcional) e oferece botões imediatos **Abrir** (via `bb::system::InvokeManager` `bb.action.OPEN` / `bb.action.VIEW`) e **Compartilhar** (`bb.action.SHARE`) sem o usuário precisar sair do navegador.

### ADR-006 — Teclado Físico QWERTY e Acentuação PT-BR (`RF11`, `RTA06`)
- **Decisão:** Máquina de estados de foco (`ShortcutController`) acoplada a um filtro global de eventos no `bb::cascades::Application` + `ForeignWindowControl`:
  - Quando `pageInputFocused == false` e `uiInputFocused == false`, teclas físicas disparam atalhos imediatos (`T` topo, `B` fim, `Espaço` rolar abaixo, `Shift+Espaço` rolar acima, `R` recarregar, `L` barra de URL, `N` nova aba, `W` fechar aba, `F` buscar na página, `I`/`O`/`0` zoom, `K` favoritos, `H` histórico, `D` downloads, `P`/`Backspace` voltar).
  - Ao focar `<input>`, `<textarea>` ou `[contenteditable]` na página web, o motor envia `input_focus_changed(true)`; o Cascades suspende imediatamente todos os atalhos de tecla única e encaminha teclas + entrada UTF-8 composta (acento agudo/til/cedilha via IME/Alt do BB10) para a `WebContents`.
  - A tecla **`Esc`** (ou `Sym` / gesto de retorno quando configurado) permanece sempre interceptada como saída de emergência de foco de campo, barra de busca ou modo tela cheia.

### ADR-007 — Pipeline Gráfico EGL 1.4 / OpenGL ES 2.0 com Fallback Automático para Skia CPU (`RNF04`)
- **Decisão:** O backend Ozone `qnx_screen` tenta inicializar EGL 1.4 + OpenGL ES 2.0 sobre a `SCREEN_CHILD_WINDOW` (`SCREEN_USAGE_OPENGL_ES2`). Caso ocorra falha de inicialização EGL, limite de texturas no Adreno 225 ou erro de contexto após retorno de segundo plano, o supervisor reinicia/alterna automaticamente para rasterização por software Skia CPU (`--disable-gpu` com `SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE`), mantendo preferência persistida nas configurações.

### ADR-008 — Bloqueador Leve de Anúncios e Rastreadores (`RF10`)
- **Decisão:** Ativado por padrão com lista compacta embutida (`assets/adblock/default_blocklist.txt`), filtragem O(rótulos × log N) por sufixo de domínio sem expressões regulares pesadas e suporte a regras personalizadas/exceções (`@@||dominio^`) armazenadas em SQLite. Reduz tráfego, parsing JS de terceiros e consumo de RAM no Q5.

### ADR-009 — Isolamento de Licenças e Política de Risco (`RNF08`)
- **Decisão:**
  - Todo o código original do EstagiBrowser (`ui/`, `core/`, `engine/stub_bb10/`, `engine/mock/`, `scripts/`, `docs/`) é licenciado sob **MPL-2.0** ([LICENSE](../LICENSE)).
  - Os patches e adaptações de código-fonte destinados à árvore do Chromium 120 (`engine/chromium_qnx/`) são mantidos em diretório separado sob cabeçalho compatível **BSD-3-Clause** (mesma licença upstream do Chromium), escritos de forma limpa e independente para acoplamento `ForeignWindowControl` e protocolo UDS NDJSON.
  - **Divulgação explícita de risco (`RNF08`):** A execução obrigatória em `--single-process` remove o isolamento de *sandbox* entre sites e processo do navegador no QNX 6.5. Como mitigação, o `bar-descriptor.xml` solicita apenas as permissões mínimas indispensáveis (`run_native`, `access_internet`, `access_shared`, `play_audio`, `post_notification`), sem acesso PIM (contatos/e-mails/SMS) nem câmera/microfone.
