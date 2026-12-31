# Relatório Técnico — Modificações para Compilar Chromium 120 (QNX ARMv7) no Google Colab

> **Projeto:** EstagiBrowser (`com.estagiarius.estagibrowser`) — Navegador nativo **Chromium 120 + Cascades** para **BlackBerry Q5 (BB10 10.3.3, ARMv7)**  
> **Branch:** `feat/estagibrowser-v1` (commits `2ef75a6` → `5beed33`)  
> **Ambiente de Build:** Google Colab High-RAM (Ubuntu 24.04 x86_64, 8 vCPUs, ~51 GiB RAM, ~170 GiB disco livre, **sem Docker**)

---

## 1. Visão Geral e Status Atual

Compilar o motor `content_shell` do **Chromium 120** para **QNX Neutrino 6.5 / BlackBerry 10 (`armv7-unknown-nto-qnx8.0.0eabi`)** fora do container Docker original do port (`sw7ft/chromium-for-bb10`) exige superar **quatro camadas de incompatibilidade**:

1. **Ambiente Colab (sem Docker):** extrair o sysroot e o toolchain GCC 9.3.0 de uma imagem Docker diretamente via HTTP/OCI, e equipar o Ubuntu 24.04 para rodar binários host 32-bit (`i386`) e compilar ferramentas auxiliares 32-bit (`mksnapshot`).
2. **Pipeline retomável:** quebrar o build monolítico (~18.238 alvos GN) em **5 etapas retomáveis** (`base` → `skia` → `v8` → `third_party/blink/renderer/core` → `content_shell`) com `SKIP_SYNC=1`.
3. **Headers do Sysroot QNX (`/root/qnx800/include`):** compatibilizar a libc/headers Dinkumware do QNX 6.5 + `libstdc++ 9.3.0` com o **Clang 17** em C++17.
4. **Subrepositórios (`DEPS`) do Chromium:** como `boringssl`, `perfetto`, `skia` e `v8` são repositórios Git independentes dentro de `third_party/` e `v8/`, o `qnx-port.patch` principal do `chromium/src` não aplica correções neles — exigindo patches idempotentes no nosso script de build.

### Progresso das 5 Etapas
| Etapa | Alvo Ninja | Status | Resultado |
| :--- | :--- | :--- | :--- |
| **1/5** | `base` | ✅ **100% Concluída** | `obj/base/libbase.a` (+ `partition_alloc`, `boringssl`, `icu`, `zlib`, `perfetto`, `protoc`) |
| **2/5** | `skia` | ✅ **100% Concluída** | `obj/skia/libskia.a` (+ `libjpeg`, `libpng`, `libwebp`, `wuffs`, `freetype`, `harfbuzz`) |
| **3/5** | `v8` | 🔄 **Em compilação** | `cppgc_base`, `v8_bigint`, `v8_heap_base`, `v8_libbase`, `v8_libplatform` prontos; compilando `mksnapshot` e núcleo V8 |
| **4/5** | `third_party/blink/renderer/core` | ⏳ Aguardando | Próxima etapa automática |
| **5/5** | `content_shell` | ⏳ Aguardando | Link final com `ld.lld-17` + `patchelf` (`/usr/lib/ldqnx.so.2`) |

```mermaid
flowchart LR
    A["Docker Hub<br/>sw7ft/bb10-gcc9:latest"] -->|"extract-sysroot-no-docker.py<br/>(HTTP + tar, sem Docker)"| B["/root/qnx800 + /content/qnx-env"]
    B --> C["Shims & Patches QNX<br/>(/root/qnx800/include)"]
    D["Chromium 120 +<br/>sw7ft qnx-port.patch +<br/>EstagiBrowser IPC"] --> E["Patches Subrepos DEPS<br/>(BoringSSL, Perfetto, Skia, V8)"]
    C --> F["gn gen out/qnx-arm<br/>(18.238 alvos)"]
    E --> F
    F --> G["Ninja em 5 Etapas<br/>base → skia → v8 → blink → content_shell"]
    G --> H["patchelf + Google Drive<br/>(.tar.gz)"]
```

---

## 2. Bloco 1 — Infraestrutura do Colab (Sem Docker) e Pipeline

Todas as mudanças de orquestração foram feitas em [build-chromium-qnx.sh](file:///home/antigravity/Estagiarius/EstagiBrowser/scripts/build-chromium-qnx.sh), [extract-sysroot-no-docker.py](file:///home/antigravity/Estagiarius/EstagiBrowser/scripts/extract-sysroot-no-docker.py) e [build_chromium_qnx_colab.ipynb](file:///home/antigravity/Estagiarius/EstagiBrowser/notebooks/build_chromium_qnx_colab.ipynb).

| Problema Encontrado | Causa Raiz | Solução Implementada | Commits |
| :--- | :--- | :--- | :--- |
| **Build monolítico difícil de retomar no Colab** | Se uma sessão do Colab cair ou falhar num erro de compilação, perder o progresso ou refazer `gclient sync` desperdiça horas. | Criação dos modos `STAGED_BUILD=1` (5 alvos em sequência), `SKIP_SYNC=1` (retoma direto no `gn`/`ninja`), `COMPONENT_BUILD` e `LOW_MEM_LINK` (`--icf=none` no `ld-wrapper.sh`). | `2ef75a6` |
| **Colab não permite rodar daemon Docker** | A imagem `sw7ft/bb10-gcc9:latest` (19 camadas, ~5,3 GiB) contém o NDK BB10 e o toolchain QNX GCC 9.3.0. | Criado [extract-sysroot-no-docker.py](file:///home/antigravity/Estagiarius/EstagiBrowser/scripts/extract-sysroot-no-docker.py) em Python puro falando direto com a API Docker Registry v2, suportando *whiteouts* OCI, filtros por prefixo e `--start-layer`. | `3705471`, `34a046e` |
| **`/root/qnx800` ausente após extração inicial ou cache antigo** | O toolchain GCC 9.3.0 não está solto na raiz da imagem: fica compactado na **camada 19** em `root/toolchain-gcc9-archive/toolchain_transfer/qnx800_toolchain_20251026.tar.gz`. | A célula do Colab extrai e armazena o toolchain no cache; além disso, o build o recupera da camada 19 se necessário, corrige o link `/root/qnx800` e valida `cmath` antes de compilar. | `c98743e` |
| **`arm-blackberry-qnx8eabi-ar` ausente ao criar archives** | O archiver é configurado em `build/toolchain/qnx/BUILD.gn`, não em `build/config/qnx/BUILD.gn`; o executável `ar` do toolchain extraído também não existe. O wrapper `g++` do host é ELF 32-bit x86 (`i386`) e precisa do runtime multilib no Ubuntu 24.04. | Alterar somente o `ar` de `qnx_arm` no arquivo correto para `llvm-ar-17` (incluído nas dependências do Colab e Docker), mantendo o linker GCC QNX; instalar o runtime `i386` e configurar `QNX_HOST`/`QNX_TARGET` para o wrapper. | `83202d9`, `8bf61b4`, `b390a7d`, `5beed33` |
| **`depot_tools` falhando em `ninja --version`** | O wrapper `ninja` do `depot_tools` exige o bootstrap inicial do Python interno (`python3_bin_reldir.txt`). | Execução explícita de `/opt/depot_tools/ensure_bootstrap` na Célula 2. | `d8c7239` |
| **Sysroot errado + logs ocultos no Colab** | O detector escolhia `target-override` antes de `qnx6`, e `subprocess.run` escondia `stdout`/`stderr` até o fim do processo. | Prioridade explícita para `qnx6` / `/root/qnx800` e troca para `subprocess.Popen` com streaming linha a linha. | `9817d8f` |
| **`gclient sync` travando com `EOFError` no Perfetto** | Arquivo residual `chrome_input_with_frame_view.pftrace` disparava prompt interativo `Press a key`; usar `yes \|` causava `SIGPIPE` (exit 141) sob `set -o pipefail`. | Limpeza prévia de `base/tracing/test/data/*.pftrace` e alimentação de stdin via here-string (`<<< $'\n\n\n\n\n'`). | `906adee` |
| **Falha ao aplicar `qnx-port.patch` e `mp-gpu-navigation.patch`** | 4 arquivos binários `qnx_test_captures/*` não possuíam linha `index` completa para `git apply`; `mp-gpu-navigation.patch` é opcional para multi-processo. | Uso de `git apply --exclude='qnx_test_captures/*'` e skip do `mp-gpu-navigation.patch` (usamos `--single-process`). | `8508419`, `9cf1ca0` |
| **`gn gen` falhando por falta de `nss.pc`** | O toolchain auxiliar do host (`clang_x64`, usado para compilar `protoc` e geradores) precisa de headers de desenvolvimento Linux. | A célula de preparação instala as dependências de host; o script de build verifica `nss.pc` e, se ausente em Debian/Ubuntu com root, instala `libnss3-dev` e `libnspr4-dev`. | `82c7fe2` |
| **`-include bit` ausente ao compilar C++ para QNX** | O port força o header C++20 `<bit>`, que não existe no `libstdc++ 9.3.0` do sysroot usado com `-nostdinc++`. | O script remove essa inclusão forçada, desnecessária após substituir o uso afetado de `std::popcount` por builtin. | `44289ad` |
| **`clang_x86_v8_arm` sem `<atomic>` ao compilar V8 `mksnapshot`** | Para gerar o snapshot do V8 ARM 32-bit, o Chromium compila o `mksnapshot` no host Linux em **x86 32-bit (`-m32`)**, exigindo headers e runtime `libstdc++` multilib; instalar apenas dependências sem testar o caminho do Clang deixou a falha passar até o Ninja. | O build agora testa `clang++-17 -m32` com `<atomic>` antes de configurar GN e, como root no Ubuntu, reinstala `g++-multilib`, `gcc-multilib` e runtimes i386 se necessário; a célula de dependências do Colab também executa o teste antecipadamente. | `5beed33` |
| **Google Benchmark sem `std::stoi`, `std::stoul` e `std::stod` no QNX** | O libstdc++ 9.3 do toolchain QNX desativa `_GLIBCXX_USE_C99_STDLIB`, que condiciona essas conversões na `<string>`; os aliases no header interno de Google Benchmark falham mesmo com o alvo em C++17. | O script omite somente esses aliases de utilidade no header privado ao compilar para QNX; a busca no código da dependência não encontrou chamadas internas a essas funções. | `35014af` |

---

## 3. Bloco 2 — Shims e Ajustes nos Headers do Sysroot QNX (`/root/qnx800/include`)

O QNX Neutrino 6.5 (base do BB10 10.3.3) é POSIX, mas não possui vários headers específicos de Linux/GNU esperados pelo Chromium 120, e alguns headers originais da biblioteca Dinkumware entram em conflito com o **Clang 17** em modo C++17. Todos os shims abaixo são criados de forma **idempotente** em [build-chromium-qnx.sh](file:///home/antigravity/Estagiarius/EstagiBrowser/scripts/build-chromium-qnx.sh).

| Arquivo no Sysroot | Erro Original | Solução Aplicada | Commit |
| :--- | :--- | :--- | :--- |
| `/root/qnx800/include/link.h` | `'link.h' file not found` no `partition_alloc` | Criado shim que encaminha para `<sys/elf.h>` / `<sys/link.h>` e define `ElfW(type)`. | `2461646` |
| `/root/qnx800/include/elf.h` | `'elf.h' file not found` em `base/profiler/module_cache_posix.cc` | Criado shim encaminhando para `<sys/elf.h>`, `<sys/elf_32.h>`, `<sys/elf_64.h>`, `<sys/elf_notes.h>` + macros GNU (`ELFMAG`, `SELFMAG`, `NT_GNU_BUILD_ID`, `ElfW`). | `4834dd5` |
| `/root/qnx800/include/sys/syscall.h` e `syscall.h` | `'sys/syscall.h' file not found` em `partition_alloc` | Criado shim definindo `__NR_gettid`/`SYS_gettid` e `static inline long syscall(...)` retornando `-1` com `ENOSYS`. | `b135944` |
| `/root/qnx800/include/execinfo.h` | `'execinfo.h' file not found` em `stack_trace_posix.cc` | Criado shim com stubs `backtrace`, `backtrace_symbols` e `backtrace_symbols_fd`. | `b135944` |
| `/root/qnx800/include/asm/hwcap.h` e `sys/auxv.h` | `'asm/hwcap.h' file not found` em `zlib/cpu_features.c` | Criados shims com `getauxval(AT_HWCAP)` reportando **`HWCAP_NEON` ativo** (ARMv7 Cortex-A9 / Krait do Q5 tem NEON) e **ARMv8 CRC32/PMULL desativados**. | `8440ad4` |
| `/root/qnx800/include/locale.h` | Erro de linkage C vs C++ em `inline struct lconv *localeconv(void)` sob Clang 17 | Adicionado `extern "C"` antes da função `inline localeconv()` no header. | `ad5b2f8` |
| `/root/qnx800/include/math.h` | Ambiguidade de sobrecarga em `std::fmod` / `std::pow` (`plurrule.cpp` do ICU) entre templates `_TGEN_*` do QNX e `<cmath>` da `libstdc++` 9.3.0 | Após testar desabilitar todos os `_TGEN_*` (o que ocultou `log2`), refinamos para **manter os templates de 1 argumento** (`_TGEN_R`, preservando `log2`) e desabilitar **apenas os multi-argumento** (`_TGEN_R2`, `_TGEN_RC2`, `_TGEN_RI`, `_TGEN_RX`, `_TGEN_R3`). | `da36bb8`, `dd22fde`, `77a917f` |
| `/root/qnx800/include/sys/resource.h` | `field has incomplete type 'struct timeval'` em `base/posix/can_lower_nice_to.cc` | Inserido `#include <sys/time.h>` no topo de `sys/resource.h`. | `3f7c876` |

---

## 4. Bloco 3 — Patches nos Subrepositórios (`DEPS`) do Chromium 120

Como `boringssl`, `perfetto`, `skia` e `v8` são subrepositórios independentes, o patch principal do Chromium (`qnx-port.patch`) não os modifica. Cada ajuste foi adicionado de forma idempotente em [build-chromium-qnx.sh](file:///home/antigravity/Estagiarius/EstagiBrowser/scripts/build-chromium-qnx.sh):

### 4.1 BoringSSL (Etapa 1 — `base`)
* **`third_party/boringssl/src/crypto/rand_extra/getentropy.c`** (`c85d5f2`):
  * **Erro:** declaração implícita de `getentropy()`, inexistente na libc do BB10/QNX 6.5.
  * **Correção:** implementada `qnx_bb10_getentropy()` lendo bytes criptográficos diretamente de `/dev/urandom` sob `#if defined(__QNX__)`.

### 4.2 Perfetto (Etapa 1 — `base`)
* **`third_party/perfetto/include/perfetto/base/build_config.h`** (`9f7d994`):
  * **Erro:** `#error OS not supported`.
  * **Correção:** incluído `defined(__QNX__)` na ramificação POSIX sem `epoll`/`timerfd` (`PERFETTO_OS_FREEBSD`).
* **`third_party/perfetto/src/base/unix_socket.cc`** (`3f6f921`):
  * **Erro:** `incomplete type 'struct timeval'`.
  * **Correção:** adicionado `#include <sys/time.h>`.
* **`third_party/perfetto/src/trace_processor/util/regex.h`** (`0661632`, `256c38c`):
  * **Erro:** `Regex(Regex&) = delete` sem `const` falhava no `<optional>` da `libstdc++ 9.3.0` sob Clang 17.
  * **Correção:** ajustados apenas copy constructor/assignment (`Regex&` com lookahead `(?!&)`) para `const Regex&`, preservando o move constructor/assignment (`Regex&&`) não-const.
* **`third_party/perfetto/src/tracing/ipc/posix_shared_memory.{h,cc}`** e **`system_tracing_backend.cc`** (`9d75a18`, `ce9dcec`):
  * **Erro:** `PosixSharedMemory` não era declarado porque o `#if` de plataforma no topo do arquivo listava apenas Linux/Android/Apple.
  * **Correção:** adicionado `|| defined(__QNX__)` na guarda de plataforma de `posix_shared_memory.{h,cc}`, liberando todo o módulo IPC do Perfetto.

### 4.3 Skia (Etapa 2 — `skia`)
* **`third_party/skia/include/private/base/SkFeatures.h`** e **`skia/config/SkUserConfig.h`** (`00bae04`):
  * **Erro:** `'ApplicationServices/ApplicationServices.h' file not found` em `SkCTFont.cpp` e `SkCreateCGImageRef.cpp`.
  * **Causa:** como o Clang QNX não define `__unix__`, o `#else` da detecção de plataforma do Skia caía por engano em **`SK_BUILD_FOR_MAC`**.
  * **Correção:** definido `SK_BUILD_FOR_UNIX` para `__QNX__`.
* **`third_party/skia/src/gpu/ganesh/GrAutoLocaleSetter.h`** (`10fe2a2`):
  * **Erro:** `newlocale`, `uselocale` e `freelocale` não declarados.
  * **Correção:** forçado `HAVE_LOCALE_T=0` no `__QNX__` (mesmo comportamento do Android/uClibc).
* **`third_party/skia/src/base/SkContainers.cpp`** (`5b5a517`):
  * **Erro:** `malloc_usable_size` não declarado na libc do QNX.
  * **Correção:** excluído `__QNX__` do bloco `malloc_usable_size`, usando o fallback nativo `completeSize = size`.
* **`third_party/skia/src/core/Sk4px.h`** (`c89eec7`) e **`third_party/skia/src/gpu/graphite/geom/IntersectionTree.cpp`** (`7cfa2f1`):
  * **Erro:** `static_assert` de alinhamento/tamanho falhando (`8 == 16` em `Sk4px` e `1072 == 1064` em `LeafNode`).
  * **Causa:** na ABI ARMv7 EABI do QNX, vetores NEON 128-bit têm alinhamento padrão de 8 bytes em vez de 16 bytes.
  * **Correção:** adicionado `alignas(16)` em `class Sk4px` e `class LeafNode`, satisfazendo os `static_assert`s e eliminando acessos desalinhados NEON.

### 4.4 V8 (Etapa 3 — `v8`, atualmente em compilação)
* **`v8/src/base/platform/memory.h`** (`0788537`):
  * **Erro:** `malloc_usable_size` não declarado.
  * **Correção:** `MallocUsableSize` retorna `0` sob `#if defined(__QNX__)` (fallback oficial do V8).
* **`v8/src/base/strings.h`** (`21524cb`):
  * **Erro:** `unknown type name 'va_list'`.
  * **Correção:** adicionado `#include <stdarg.h>`.
* **`v8/src/base/platform/platform-posix.cc`** (`17dcfda`):
  * **Erros:** `madvise` e `pthread_getattr_np` não existem no QNX 6.5.
  * **Correção:**
    1. Substituído `madvise(..., MADV_DONTNEED)` por `posix_madvise(..., POSIX_MADV_DONTNEED)` no `__QNX__`.
    2. Substituído `pthread_getattr_np` por uma chamada nativa QNX Neutrino (`devctl` com `DCMD_PROC_TIDSTATUS` em `/proc/self/as`), obtendo o topo real da pilha (`st.stkbase + st.stksize`) da thread atual para o coletor de lixo (`cppgc`).

---

## 5. Por Que Tudo Isso Foi Feito de Forma Idempotente

Cada correção foi gravada diretamente em [build-chromium-qnx.sh](file:///home/antigravity/Estagiarius/EstagiBrowser/scripts/build-chromium-qnx.sh) com verificação prévia (marcadores ou checagem de existência), garantindo duas coisas críticas:

1. **Retomada instantânea no Colab (`SKIP_SYNC=1`):** nenhum arquivo já compilado pelo Ninja é recompilado desnecessariamente; ao corrigir um erro e rodar a Célula 5 de novo, o build retoma exatamente do alvo onde parou.
2. **Reprodutibilidade total:** se você abrir uma nova sessão limpa do Colab no futuro (ou clonar o repositório em outra máquina Linux), todas essas 34 correções serão aplicadas automaticamente sem intervenção manual.
