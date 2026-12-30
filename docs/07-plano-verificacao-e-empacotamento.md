# Plano de Verificação, Compilação e Empacotamento — EstagiBrowser

## 1. Suíte de Testes Automatizados no Host Linux (`x86_64`)

Executada via `./scripts/build-host.sh` (`cmake` + `ctest --output-on-failure`), validando **9 suítes** independentes (com verificação `TEST_CHECK` sempre ativa) antes da geração do pacote ARMv7:

| ID | Executável CTest | Cobertura Principal |
| :--- | :--- | :--- |
| **T01** | `test_url_resolver` | URLs completas, domínios parciais (`https://` padrão), `localhost`/IPs, DuckDuckGo e outros buscadores, codificação UTF-8 PT-BR (`RF01`). |
| **T02** | `test_json_ipc_protocol` | Serialização/parsing NDJSON de comandos e eventos, acentuação UTF-8 e `\uXXXX`, proteção contra linhas malformadas ou > 1 MiB (`RTA05`/`RTA06`). |
| **T03** | `test_storage_manager` | Inicialização do esquema SQLite WAL a partir de `docs/05-modelo-dados-sqlite.sql`, pastas/favoritos, histórico suprimido em modo privado, busca rápida, downloads, limpeza seletiva (`RF07`–`RF09`). |
| **T04** | `test_tab_memory_governor` | Equação Q5 (`560 / 680 / 520 / 760 MiB`), descarte LRU protegendo aba ativa/mídia/download, limite `max_live_tabs=3`, UA/zoom por aba (`RF04`, `RF05`, `RNF01`). |
| **T05** | `test_content_blocker` | Regras hosts (`0.0.0.0`), Adblock (`\|\|dom^`), exceções (`@@\|\|dom^`), correspondência por subdomínio e contadores (`RF10`). |
| **T06** | `test_shortcut_controller` | Mapeamento QWERTY fora de foco, bloqueio estrito durante `pageInputFocused` e `uiInputFocused`, e prioridade invariável de `Esc` (`RF11`, `RTA06`). |
| **T07** | `test_ipc_e2e_supervisor` | Integração real via UDS com processo filho `estagibrowser_engine_mock`: handshake, navegação + progresso, múltiplas abas, alternância de foco, AdBlock, download gravado em disco, modo privado, ping/pong e recuperação limpa após `SIGKILL` (`RNF07`). |
| **T08** | `test_chromium_ipc_bridge` | Compila e testa diretamente `QnxIpcBridge` (`engine/chromium_qnx/`) sobre UDS para todos os comandos/eventos + filtro AdBlock + idempotência do script `apply_estagibrowser_integration.py`. |
| **T09** | `test_qml_static_validator` | Valida todas as views QML Cascades 1.4 (`ui/assets/*.qml`) contra propriedades inválidas e valida 100% dos membros `browserApp.*` e `viewportCtrl.*` em C++ (`scripts/validate-qml.py`). |

---

## 2. Compilação Cruzada BB10 ARMv7 (`armle-v7`) e Chromium 120 QNX

### 2.1 Shell Cascades (`estagibrowser`) + Stub Nativo (`content_shell_stub`)
Executado via `./scripts/build-bb10.sh` dentro de `ghcr.io/zsavajji/bb10-cxx20:latest` usando `/opt/bb10-toolchain.cmake` (Qt 4.8.6 + Cascades 1.4 + Dinkumware STL):
- Gera `build/bb10/ui/estagibrowser` (`ELF 32-bit LSB executable, ARM, EABI5`).
- Gera `build/bb10/engine/content_shell_stub` (`ELF 32-bit LSB executable, ARM, EABI5`), que abre uma `SCREEN_CHILD_WINDOW` real via `libscreen` acoplada ao `windowGroup` do Cascades.

### 2.2 Motor Chromium 120 QNX (`content_shell`)
Pipeline completo automatizado em `scripts/build-chromium-qnx.sh` + `docker/Dockerfile.chromium-qnx` (baseado em `sw7ft/bb10-gcc9:latest`) + `engine/chromium_qnx/`:
- Requer host Linux `x86_64` com `depot_tools`, Clang 17, LLD 17, `patchelf`, ~65–80 GB livres em disco e >= 16 GB de RAM recomendados para linkagem monolítica (ou >= 8 GB + swap usando `COMPONENT_BUILD=1 LOW_MEM_LINK=1`).
- Suporta compilação em etapas retomáveis (`STAGED_BUILD=1`, padrão: `base` → `skia` → `v8` → `third_party/blink/renderer/core` → `content_shell`), retomada sem re-sync (`SKIP_SYNC=1`), linkagem de baixa memória (`LOW_MEM_LINK=1`, aplicando `--icf=none` e `--threads=1` no `ld.lld-17`) e modo modular em bibliotecas `.so` (`COMPONENT_BUILD=1`, que copia automaticamente as `.so` para `third_party/chromium-prebuilt/lib/`, excluindo `ldqnx.so*` e `libsafe_strlen.so*`).
- Faz checkout do commit base `ad76543128c308a9afdfc1ecf5b3f714886446c1`, aplica o port base QNX (`sw7ft/chromium-for-bb10`), executa `engine/chromium_qnx/apply_estagibrowser_integration.py`, configura `out/qnx-arm/args.gn` + `ld-wrapper.sh` (`ld.lld-17`), compila `content_shell`, verifica interpretador ELF `/usr/lib/ldqnx.so.2` via `patchelf` e posiciona binário, ativos `.pak`/`icudtl.dat`/`snapshot_blob.bin` e runtimes C++ seguros (`libstdc++.so.6`, `libgcc_s.so.1`, `libm.so.2` — nunca `ldqnx.so.2`) em `third_party/chromium-prebuilt/`.
- Quando `third_party/chromium-prebuilt/content_shell` está presente, `./scripts/package-bar.sh` o empacota automaticamente (junto com todas as `.so` em `third_party/chromium-prebuilt/lib/`) e o `EngineSupervisor` o seleciona com prioridade sobre `content_shell_stub` (com fallback automático para `--disable-gpu` se EGL falhar nos primeiros 8 s).

---

## 3. Empacotamento `.bar` e Checklist de Aceite no BlackBerry Q5

Executado via `./scripts/package-bar.sh`:
- Gera `build/bb10/com.estagiarius.estagibrowser.bar` via `blackberry-nativepackager -devMode` + `.sha256`.
- Valida via `unzip -l` presença de `app/native/estagibrowser`, `app/native/content_shell_stub` (e `app/native/chromium/content_shell` quando presente), `app/native/assets/main.qml`, `app/native/assets/certs/cacert.pem` e `app/native/assets/adblock/default_blocklist.txt`.

### Checklist de Campo no BlackBerry Q5 (`TC-Q5-01` .. `TC-Q5-15`)
- [ ] **TC-Q5-01 (CA-01):** Instalar `.bar` via Sachesi/DBBT/`sud_install_package` no Q5 (10.3.3 root); abrir app e confirmar Speed Dial nativo em <= 5 s.
- [ ] **TC-Q5-02 (`RF01`):** Digitar termo simples (busca DuckDuckGo), domínio parcial (`wikipedia.org`) e URL completa; confirmar resolução correta.
- [ ] **TC-Q5-03 (`RF02`, `RF03`, `RNF06`, CA-03):** Navegar em site HTTPS moderno (TLS 1.2/1.3); validar cadeado seguro, título, progresso e Voltar/Avançar/Recarregar/Parar.
- [ ] **TC-Q5-04 (`RNF02`–`RNF04`):** Minimizar para *Active Frame*, bloquear tela e reabrir; confirmar redução de CPU/GPU e continuidade sem corrupção EGL (ou fallback Skia CPU).
- [ ] **TC-Q5-05 (`RF14`, `RNF05`, CA-02):** Verificar viewport 720×720 no `ForeignWindowControl`, retração de barras ao rolar, tela cheia HTML5, botões de volume e gestos de borda do BB10.
- [ ] **TC-Q5-06 (`RF11`, `RTA06`, CA-04):** Testar atalhos (`T`, `B`, `Espaço`, `R`, `L`, `W`, `F`, `I`/`O`/`0`) fora de foco e digitação PT-BR acentuada (`áéíóúãõç`) dentro de `<input>` sem disparo de atalhos; sair com `Esc`.
- [ ] **TC-Q5-07 (`RF12`):** Copiar/colar via `Clipboard` e compartilhar link pelo `InvokeManager`.
- [ ] **TC-Q5-08 (`RF04`, `RNF01`, `RNF07`, CA-05):** Abrir 4 abas pesadas; validar descarte LRU acima do teto (~680 MB), simular queda do motor (`kill -9`) e recarregar aba pelo banner sem fechar o shell Cascades.
- [ ] **TC-Q5-09 (`RF05`):** Alternar User-Agent Mobile/Desktop na aba atual e confirmar recarga.
- [ ] **TC-Q5-10 (`RF06`):** Usar *Find in Page* e controle de zoom.
- [ ] **TC-Q5-11 (`RF07`):** Criar pasta, salvar/fixar favorito no Speed Dial e pesquisar no histórico SQLite.
- [ ] **TC-Q5-12 (`RF08`):** Baixar arquivo para `/accounts/1000/shared/downloads/`, pausar/retomar e abrir pelo `InvokeManager`.
- [ ] **TC-Q5-13 (`RF09`):** Navegar em aba privada e confirmar ausência no histórico + limpeza seletiva.
- [ ] **TC-Q5-14 (`RF10`):** Validar bloqueio de domínio da lista e incremento do contador na UI.
- [ ] **TC-Q5-15 (`RF13`):** Tocar em link `http://`/`https://` no BlackBerry Hub e confirmar invocação direta do EstagiBrowser.
