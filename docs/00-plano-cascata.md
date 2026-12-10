# Plano Mestre em Cascata (*Waterfall*) — EstagiBrowser (`com.estagiarius.estagibrowser`)

| Metadado | Valor |
| :--- | :--- |
| **Produto** | **EstagiBrowser** — Cliente de Navegador Web Nativo (Chromium 120 + BlackBerry Cascades) |
| **Application ID** | `com.estagiarius.estagibrowser` |
| **Dispositivo-Alvo** | BlackBerry Q5 (BlackBerry 10.3.3 com acesso root, arquitetura `armle-v7`, tela `720×720` px / 328 ppi, 2 GB RAM, CPU dual-core 1,2 GHz, GPU Adreno 225, teclado físico QWERTY) |
| **Escopo da Versão 1.0** | Especificação completa (`RF01`–`RF14`, `RNF01`–`RNF08`, `RTA01`–`RTA08`) e 5 Critérios de Aceitação MVP |
| **Licenciamento** | Shell Cascades, `core/`, ponte IPC e scripts sob **MPL-2.0** ([LICENSE](../LICENSE)); patches upstream Chromium 120 QNX isolados sob **BSD-3-Clause** (ADR-009) |
| **Branch de Desenvolvimento** | `feat/estagibrowser-v1` (ramificada de `main`) |
| **Metodologia de Engenharia** | Modelo em Cascata (*Waterfall*) com 6 fases sequenciais e *Stage Gates* formais |

---

## 1. Ciclo de Vida em Cascata (*Stage Gates*)

No EstagiBrowser, nenhuma fase de implementação é iniciada sem a consolidação e aprovação formal dos artefatos da fase anterior no respectivo *Stage Gate*. Alterações após um Gate aprovado exigem análise de impacto na [Matriz de Rastreabilidade](02-matriz-rastreabilidade.md) e atualização da linha de base (*baseline*).

```mermaid
flowchart LR
    F1["Fase 1: Analise e Baseline ERS"] --> G1{"Gate 1: Escopo e ADRs"}
    G1 --> F2["Fase 2: Arquitetura HLD/LLD e Contratos"]
    F2 --> G2{"Gate 2: Revisao Contratos e UI"}
    G2 --> F3["Fase 3: Implementacao Modular"]
    F3 --> G3{"Gate 3: Compilacao Host + ARMv7"}
    G3 --> F4["Fase 4: Verificacao e Testes"]
    F4 --> G4{"Gate 4: Aprovacao CTest 9/9"}
    G4 --> F5["Fase 5: Empacotamento .bar e Aceite Q5"]
    F5 --> G5{"Gate 5: Aceite Hardware Q5"}
    G5 --> F6["Fase 6: Manutencao e Evolucao"]
```

---

## 2. Detalhamento das Fases

| Fase | Objetivo | Atividades Principais | Entregáveis | Critério de Saída (*Gate*) |
| :--- | :--- | :--- | :--- | :--- |
| **Fase 1 — Análise e Congelamento de Requisitos** | Eliminar ambiguidades da especificação, calibrar o orçamento matemático de RAM para os 2 GB do Q5 e congelar decisões arquiteturais (ADRs 001–009). | Análise de `RF01..RF14`, `RNF01..RNF08`, `RTA01..RTA08`; cálculo de orçamento de memória; definição de DuckDuckGo + Speed Dial nativo + fluxo híbrido de downloads; estratégia de build na VM. | [01-escopo-e-decisoes.md](01-escopo-e-decisoes.md), [02-matriz-rastreabilidade.md](02-matriz-rastreabilidade.md) | **Gate 1 (Aprovado):** Baseline de requisitos, ADRs e exclusões de escopo congelados. |
| **Fase 2 — Arquitetura de Software e Projeto Detalhado (HLD/LLD)** | Especificar os dois processos (`estagibrowser` e `content_shell`), o acoplamento `ForeignWindowControl`/`libscreen`, o contrato IPC NDJSON, o DDL SQLite, a UI 720×720 e o plano de verificação. | Diagramas de componentes e sequência; protocolo UDS NDJSON completo; DDL SQLite WAL (`SchemaSql.hpp` gerado); wireframes 1:1 e tabela de atalhos QWERTY/PT-BR; plano de testes e build Chromium QNX. | [03-arquitetura-sistema.md](03-arquitetura-sistema.md), [04-contrato-ipc.md](04-contrato-ipc.md), [05-modelo-dados-sqlite.sql](05-modelo-dados-sqlite.sql), [06-ui-q5-720x720.md](06-ui-q5-720x720.md), [07-plano-verificacao-e-empacotamento.md](07-plano-verificacao-e-empacotamento.md) | **Gate 2 (Aprovado):** Contratos IPC, DDL SQLite, ADRs e especificações de UI congelados antes da codificação. |
| **Fase 3 — Implementação Modular Sequencial** | Construir o sistema em camadas desacopladas e reproduzíveis: infraestrutura, `core/` portável, ponte Chromium 120 + mocks/stubs e Shell Cascades. | 1) Infra CMake, Dockerfiles, `bar-descriptor.xml`, bundle CA e lista AdBlock; 2) `core/` em C++ compatível com QNX Dinkumware STL (`UrlResolver`, `JsonLite`, `IpcProtocol`, `IpcTransport`, `TabManager`, `MemoryGovernor`, `StorageManager`, `ContentBlocker`, `ShortcutController`, `DownloadUtil`); 3) `engine/` (kit Chromium 120 QNX `qnx_screen` + `qnx_ipc_bridge` + `apply_estagibrowser_integration.py`, `estagibrowser_engine_mock` Linux e `content_shell_stub` BB10 `libscreen`); 4) `ui/` Cascades Qt 4.8 + QML 720×720 + `ActiveFrame` com fallback automático EGL→Skia CPU. | Código-fonte em `core/`, `engine/`, `ui/`, `assets/`, `docker/`, `scripts/`, `bar-descriptor.xml.in` | **Gate 3 (Aprovado):** Build limpo no Linux `x86_64` e cross-compilação ARMv7 (`estagibrowser` e `content_shell_stub`) no container BB10 sem erros. |
| **Fase 4 — Verificação, Validação e Testes** | Comprovar conformidade funcional e não funcional contra a Matriz de Rastreabilidade. | Suíte CTest automatizada (`9/9`): resolvedor de URL, protocolo NDJSON, SQLite CRUD/privacidade, política matemática de RAM/abas, AdBlock, máquina de atalhos QWERTY/foco, integração E2E sobre UDS (`SIGKILL` recovery), validação do `QnxIpcBridge` Chromium + script de patch idempotente e validação estática Cascades QML ↔ C++. | Suíte `tests/` aprovada (`9/9`) e roteiro de testes no Q5 | **Gate 4 (Aprovado):** 100% dos testes automatizados aprovados no host e binários ARMv7 validados via `file`. |
| **Fase 5 — Empacotamento (`.bar`) e Implantação** | Gerar o pacote `.bar` não assinado (`-devMode`) e disponibilizar o pipeline completo para compilação e acoplamento do `content_shell` Chromium 120 QNX. | Geração de ícones/splash, empacotamento via `blackberry-nativepackager -devMode` com CA bundle, lista AdBlock, ativos QML, `estagibrowser` e `content_shell_stub` (ou `content_shell` pré-compilado quando presente em `third_party/chromium-prebuilt/`), SHA-256 e inspeção `unzip -l`. | `build/bb10/com.estagiarius.estagibrowser.bar`, `.sha256`, `scripts/build-chromium-qnx.sh`, `docker/Dockerfile.chromium-qnx` | **Gate 5 (Parcial/Base Pronto para Sideload; Motor Completo via Pipeline):** `.bar` base empacotado e verificado; compilação completa do Chromium 120 QNX pronta para execução em host com >= 16 GB RAM ou via `/goal`. |
| **Fase 6 — Manutenção e Evolução** | Garantir atualização contínua do bundle CA, listas de bloqueio e ajustes de estabilidade no Adreno 225 / QNX 6.5. | Atualização periódica de `assets/certs/cacert.pem`, `assets/adblock/default_blocklist.txt`, tuning de flags V8/Skia e evolução pós-MVP. | Releases incrementais (`v1.1+`) | Controle contínuo por ciclo de mudança. |

---

## 3. Governança e Ecossistema de Build

1. **Separação estrita de ABIs:** A interface Cascades (`ui/estagibrowser`) e o stub nativo (`content_shell_stub`) compilam com o toolchain oficial BB10 10.3.1 (`Qt 4.8.6` / Dinkumware STL via `/opt/bb10-toolchain.cmake` no container `ghcr.io/zsavajji/bb10-cxx20:latest`), enquanto toda a lógica de negócio em `core/` é escrita em C++ portável compatível simultaneamente com GCC/Clang moderno no host Linux `x86_64` e com a Dinkumware STL do QNX 6.5 (`armle-v7`).
2. **Motor Chromium 120 QNX (`content_shell`):** A árvore completa do Chromium 120 requer dezenas de gigabytes de código-fonte e ~16–32 GB de RAM na linkagem com `ld.lld-17`. Para viabilizar desenvolvimento ágil e determinístico na VM (7,8 GiB RAM, 2 vCPUs), o projeto entrega:
   - Todo o kit de patches e fontes de integração do Chromium 120 QNX (`engine/chromium_qnx/`), `args.gn`, `ld-wrapper.sh`, `patch-elf.sh`, `docker/Dockerfile.chromium-qnx` e `scripts/build-chromium-qnx.sh`.
   - Um motor nativo BB10 `content_shell_stub` real com janela `libscreen` (`SCREEN_CHILD_WINDOW`) + protocolo UDS NDJSON idêntico ao do Chromium, permitindo testar imediatamente no Q5 o acoplamento `ForeignWindowControl`, atalhos QWERTY, gestão de abas, Speed Dial e recuperação de crash.
   - Um motor `estagibrowser_engine_mock` no Linux `x86_64` para validação E2E contínua na suíte CTest.
   - Detecção automática em `scripts/package-bar.sh` e `EngineSupervisor`: assim que `third_party/chromium-prebuilt/content_shell` estiver disponível, o `.bar` empacota o motor real junto às bibliotecas e ativos obrigatórios (`content_shell.pak`, `icudtl.dat`, `snapshot_blob.bin`, etc.).
3. **Empacotamento sem assinatura (`-devMode`):** Os servidores oficiais de assinatura BlackBerry ID foram descontinuados em 2022; portanto, o empacotamento usa `blackberry-nativepackager -devMode` para instalação em BlackBerry Q5 (10.3.3) com acesso root (AutoRoot V4, Sachesi, DBBT ou `sud_install_package`).
