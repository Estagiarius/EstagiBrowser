# EstagiBrowser (`com.estagiarius.estagibrowser`)

Cliente de navegador web nativo (**Chromium 120 + BlackBerry Cascades**) para **BlackBerry Q5** (BlackBerry OS 10.3.3 com acesso root, arquitetura `armle-v7`, tela `720×720` px / 328 ppi, 2 GB de RAM e teclado físico QWERTY), desenvolvido segundo o **Modelo em Cascata (*Waterfall*)**.

> **Status Atual:** **Fases 1–4 concluídas e Fase 5-Base empacotada** na branch `feat/estagibrowser-v1`.
> - Suíte automatizada no Linux host (`9/9` CTest em `Debug` com `TEST_CHECK` ativo): **100% aprovada** (inclui ponte IPC Chromium e validador estático QML Cascades).
> - Cross-compilação ARMv7 BB10 (`ui/estagibrowser` em Qt 4.8.6/Cascades 1.4 e `engine/content_shell_stub` nativo em `libscreen`): **concluída sem erros** (`ELF 32-bit LSB executable, ARM, EABI5`).
> - Pacote `.bar` não assinado (`build/bb10/com.estagiarius.estagibrowser.bar`, 361 KB, 25 arquivos): **gerado e validado** (`SHA-256: d33d125c33717b1187ab509b62a20f4ddf8a89f876f5747daa7d2848749673c4`).
> - Kit completo de compilação cruzada do motor **Chromium 120 QNX (`engine/chromium_qnx/` + `scripts/build-chromium-qnx.sh` sobre `sw7ft/bb10-gcc9:latest`)**: incluído pronto para build em host com >= 16 GiB RAM / >= 65 GiB livres em disco.

---

## Visão Geral da Arquitetura

O navegador opera em dois processos desacoplados em tempo de execução:

1. **Shell Nativo Cascades (`estagibrowser` — C++ / Qt 4.8.6 / QML 720×720):**
   - Tela inicial **Speed Dial nativo** (abertura < 2 s) e **DuckDuckGo** como buscador padrão (configurável).
   - Barras superior e inferior retráteis ao rolar (`720×720` útil em leitura), *Find in Page*, controle de Zoom e User-Agent Mobile/Desktop por aba ou global.
   - Banco **SQLite 3 WAL** local para favoritos (com pastas e fixação no Speed Dial), histórico com busca rápida, sessão de abas, regras personalizadas e fila de downloads.
   - Gerenciador de downloads para `/accounts/1000/shared/downloads/` com pausa/retomada/cancelamento, notificação BB10 e abertura/compartilhamento via `InvokeManager`.
   - Filtro global de atalhos **QWERTY** sincronizado com o foco de campos editáveis (`input_focus_changed`), garantindo digitação acentuada em PT-BR sem conflito.
   - `ActiveFrame.qml` (`SceneCover`) e suspensão de timers/GPU ao minimizar ou bloquear tela.
   - Supervisor de processo filho (`EngineSupervisor`) com recuperação controlada caso o motor web encerre inesperadamente.

2. **Motor de Renderização (`content_shell --single-process` / `content_shell_stub`):**
   - Acoplado visualmente ao `ForeignWindowControl` via `libscreen` (`SCREEN_CHILD_WINDOW` no `BB10_WINDOW_GROUP`).
   - Canal **IPC local via Unix Domain Socket** (`data/ipc/eng.sock`, permissão `0600`) usando mensagens **NDJSON**.
   - TLS 1.2/1.3 com bundle próprio de certificados raiz (`assets/certs/cacert.pem`) e filtro leve de anúncios/rastreadores (`assets/adblock/default_blocklist.txt`).

---

## Orçamento Matemático de RAM para o BlackBerry Q5 (2 GB)

| Patamar | Limite Padrão | Ação Automática |
| :--- | :---: | :--- |
| **Patamar Suave** | `560 MiB` | `trim_memory("moderate")` nos caches do motor e GC do V8 (sem descartar abas) |
| **Patamar Rígido** | `680 MiB` *(ajustável 450–850 MiB)* | Descarta abas em segundo plano por ordem LRU (protegendo aba ativa, mídia em reprodução e downloads ativos) até atingir a **meta de histerese `520 MiB`** |
| **Patamar de Emergência** | `760 MiB` | Descarta todas as abas inativas elegíveis e envia `trim_memory("critical")` |
| **Abas Vivas Simultâneas** | `3` *(ajustável 2–5)* | Evita contenção extrema no dual-core 1,2 GHz e previne encerramento pelo LMK do QNX |

---

## Compilação e Testes

### 1. Build e Testes Automatizados no Linux Host (`x86_64`)

```bash
./scripts/build-host.sh
```

Executa `cmake` em modo `Debug` (com `TEST_CHECK` ativo), compila `estagibrowser_core` + `estagibrowser_engine_mock` + `qnx_ipc_bridge` e valida **9/9 suítes CTest** (`test_url_resolver`, `test_json_ipc_protocol`, `test_storage_manager`, `test_tab_memory_governor`, `test_content_blocker`, `test_shortcut_controller`, `test_ipc_e2e_supervisor`, `test_chromium_ipc_bridge`, `test_qml_static_validator`).

### 2. Cross-Compilação ARMv7 BB10 (Cascades + Stub `libscreen`)

```bash
./scripts/build-bb10.sh
```

Utiliza a imagem Docker `ghcr.io/zsavajji/bb10-cxx20:latest` para gerar `build/bb10/ui/estagibrowser` e `build/bb10/engine/content_shell_stub` (`ELF 32-bit LSB executable, ARM, EABI5`).

### 3. Compilação Completa do Motor Chromium 120 QNX (`content_shell`)

> **Nota de hardware:** A compilação monolítica do Chromium 120 do zero requer ~65 GiB livres em disco e >= 16 GiB de RAM para linkagem com `ld.lld-17`. Para máquinas com menos RAM (8–16 GiB + swap), o pipeline suporta **build por etapas retomável** (`STAGED_BUILD=1`, padrão), **linkagem de baixa RAM** (`LOW_MEM_LINK=1`, automático < 16 GiB) e **component build modular em `.so`** (`COMPONENT_BUILD=1`).

```bash
# Build monolítico padrão em etapas retomáveis (recomendado para melhor desempenho no Q5)
./scripts/build-chromium-qnx.sh

# Build modular em múltiplas .so + baixa RAM na linkagem (máquinas com 8–16 GiB RAM + swap)
COMPONENT_BUILD=1 LOW_MEM_LINK=1 ./scripts/build-chromium-qnx.sh

# Retomar compilação interrompida sem refazer fetch/gclient sync
SKIP_SYNC=1 ./scripts/build-chromium-qnx.sh
```

O script prepara o commit base compatível do Chromium 120, aplica os patches QNX de `engine/chromium_qnx/` e executa o integrador idempotente `apply_estagibrowser_integration.py`, compila `content_shell` em etapas (`base` → `skia` → `v8` → `blink` → `content_shell`) com `args.gn` + `ld-wrapper.sh`, ajusta o interpretador ELF via `patchelf` (`ldqnx.so.2`, sem empacotar `ldqnx.so.2`/`libsafe_strlen.so`) e deposita binário, bibliotecas `.so` (quando `COMPONENT_BUILD=1`) e `.pak`/`icudtl.dat`/`snapshot_blob.bin` em `third_party/chromium-prebuilt/`.

- **Google Colab (Google AI Pro / Colab Pro High-RAM, sem Docker):** abra [notebooks/build_chromium_qnx_colab.ipynb](notebooks/build_chromium_qnx_colab.ipynb) diretamente no Colab ([Abrir no Google Colab](https://colab.research.google.com/github/Estagiarius/EstagiBrowser/blob/feat/estagibrowser-v1/notebooks/build_chromium_qnx_colab.ipynb)), que usa `scripts/extract-sysroot-no-docker.py` para extrair o sysroot de `sw7ft/bb10-gcc9:latest` via Registry v2 API e salva o pacote final no Google Drive.

### 4. Empacotamento `.bar` Não Assinado (`-devMode`)

```bash
./scripts/package-bar.sh
```

Gera `build/bb10/com.estagiarius.estagibrowser.bar` + `.sha256`. Quando `third_party/chromium-prebuilt/content_shell` está presente, o empacotador inclui automaticamente o motor Chromium completo no `.bar`; caso contrário, empacota o Shell Cascades com o `content_shell_stub` nativo em `libscreen` para validação imediata de UI, `ForeignWindowControl`, atalhos QWERTY e IPC no Q5.

---

## Documentação em Cascata (*Waterfall*)

| Documento | Conteúdo |
| :--- | :--- |
| [Plano Mestre em Cascata](docs/00-plano-cascata.md) | Fases 1–6, *Stage Gates*, governança e estratégia de toolchain. |
| [Escopo e Decisões (ADRs)](docs/01-escopo-e-decisoes.md) | ADRs 001–009, matemática de RAM 2 GB, limitações e risco `--single-process`. |
| [Matriz de Rastreabilidade](docs/02-matriz-rastreabilidade.md) | Cobertura completa de `RF01`–`RF14`, `RNF01`–`RNF08`, `RTA01`–`RTA08` e Critérios MVP. |
| [Arquitetura do Sistema](docs/03-arquitetura-sistema.md) | HLD/LLD dual-processo, diagramas de sequência e acoplamento `libscreen`. |
| [Contrato IPC](docs/04-contrato-ipc.md) | Protocolo NDJSON completo sobre Unix Domain Socket (`0600`). |
| [Modelo de Dados SQLite](docs/05-modelo-dados-sqlite.sql) | DDL SQLite WAL compilado automaticamente para `SchemaSql.hpp`. |
| [Especificação de UI Q5 (720×720)](docs/06-ui-q5-720x720.md) | Wireframes 1:1, barras retráteis, Speed Dial e tabela de atalhos QWERTY/PT-BR. |
| [Plano de Verificação e Empacotamento](docs/07-plano-verificacao-e-empacotamento.md) | Suíte CTest `9/9` (`TEST_CHECK` ativo), build ARMv7 e checklist de campo `TC-Q5-01..15`. |

---

## Licença

- Shell Cascades, biblioteca `core/`, stub/mock, scripts e documentação: **Mozilla Public License Version 2.0 (MPL-2.0)** ([LICENSE](LICENSE)).
- Fontes e patches destinados à árvore upstream do Chromium 120 (`engine/chromium_qnx/`): licença estilo **BSD-3-Clause** compatível com o Chromium.
