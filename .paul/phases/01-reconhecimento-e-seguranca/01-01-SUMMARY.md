---
phase: 01-reconhecimento-e-seguranca
plan: 01
completed: 2026-12-12T03:40:00-03:00
duration: ~35min
description: "fm1-base pinned as a submodule, JieLi toolchain and SDK installed with checked hashes, app/hello building and passing on the host and building for the target (not flashed), mul64 check clean"
type: Summary
about: "npiq FW-1"
---

# Phase 1 Plan 01: Base, toolchain e app de teste — Summary

**fm1-base `146c05cb` é submódulo; toolchain e SDK instalados fora do repositório com hash conferido; `app/hello` passa no host (31 ok, 0 FAIL) e gera `hello.fwsc` (FM-1_479600) para o alvo, sem gravar; mul64: nenhuma ocorrência.**

## Objective

Preparar a base escolhida (fm1-base + felucca-bsp), a toolchain JieLi e um app de teste, tudo no computador e sem contato com o aparelho, com licenças e `.gitignore` de dumps.

## What Was Built

| File | Purpose | Lines |
|---|---|---|
| `.gitignore` | dumps (`*.bin`, `*.img`, `*.dump`, `*dump*`), pacotes, build, wav fora de tests/golden | 37 |
| `LICENSE`, `LICENSES/GPL-3.0-only.txt` | texto da GPL-3.0 (sha256 `3972dc97…`) | — |
| `LICENSES/MPL-2.0.txt` | texto da MPL-2.0 (cópia do fm1-base) | — |
| `LICENSES/README.md` | dependências → licença → origem → commit; notas MPL §3.3 e rádios JieLi | 33 |
| `.gitmodules`, `platform/fm1-base` | submódulo fixado (fm1-base `146c05cb`, bsp `eb01a61b`) | — |
| `docs/PLATFORM.md` | base, fronteira `plat.h`, regras, risco upstream | 55 |
| `docs/BUILDING.md` | pré-requisitos, toolchain/SDK com hashes, host, alvo, checagens, id_prefix | 125 |
| `app/hello/` | template reduzido: app.c/app.h (MPL, inalterados), fm1.toml novo, tests/basic.txt adaptado, tests/screens.txt | ~730 |
| `ACCEPTANCE.md` | AC-01: XIAO → Pico (só leitura com 0xB36014) + Unbricker | edit |
| `01-01-EVIDENCE.md` | evidência reconstruível (AC-8) | — |

Fora do repositório: `~/.jieli` (toolchain 20260730.1) e `~/fw-AC79_AIoT_SDK` (3 arquivos, commit `d179b448`).

## Acceptance Criteria Results

| AC | Description | Status |
|---|---|---|
| AC-1 | Dumps e pacotes nunca entram no git | **PASS**: 9/9 falsos ignorados, 0 no status |
| AC-2 | Licenças registradas, avisos MPL preservados | **PASS** |
| AC-3 | Submódulo fixado nos commits | **PASS**: alcançável a partir de `origin/main` |
| AC-4 | Toolchain e SDK com hash conferido | **PASS**: tarball e os 3 arquivos do SDK batem |
| AC-5 | App compila e passa no host | **PASS** (após D3): exit 0, 31 ok, 0 FAIL; PNG e WAV gerados; screens.txt exit 0 |
| AC-6 | Imagem do alvo gerada, não gravada | **PASS**: `hello.fwsc` 616,895 B; mul64 "none" registrado em BUILDING.md |
| AC-7 | Nenhum caminho de código toca o aparelho | **PASS**: varredura registrada antes da 1ª execução |
| AC-8 | Evidência reconstruível | **PASS** |

## Verification Results

```
host build     exit 0   (7 unused-variable warnings in upstream host/plat_host.c)
basic.txt      exit 0   ok 31 / FAIL 0
screens.txt    exit 0
target build   exit 0   (1 unused-variable warning in upstream device/main_fm1.c:1467)
  ok  no 64-bit multiply inlined beside a load
  ok  no soft-double routines (single-precision FPU only)
  ok  image 86260 B; .ram_text 3408/32768; .data+.bss 27940/98304; pool 69384/344064
git status: nothing under build/; submodule tree: clean
```

## Deviations

| # | What | Why | Impact |
|---|---|---|---|
| D1 | Hash da GPL no plano (`8ceb4b9e…`, inserido pelo audit) estava errado | Todas as cópias, inclusive `/usr/share/common-licenses/GPL-3`, dão `3972dc97…` | Nenhum: usada a cópia do sistema como fonte independente |
| D2 | `setup_toolchain.sh` não foi executado; os passos foram reproduzidos à mão | O script instala dentro do submódulo (`.toolchain/`, `.venv`); o plano manda `~/.jieli` e submódulo intocado | Nenhum: mesmos pins e checagens; `build.py` acha `~/.jieli/toolchain` |
| D3 | `tests/basic.txt` adaptado: blocos Bluetooth trocados por checagens de "Bluetooth ausente" | O roteiro do template exige `ble = true`; o plano exige `ble = false` (16 FAIL, todos BLE) | Cobertura não-BLE mantida; teste de USB-only acrescentado |

Pequenos: `app.h` mantém `APP_NAME "TEMPLATE"` (arquivo MPL inalterado; o nome do build é HELLO pelo fm1.toml). A geração de palavras escreve `app/hello/web/words/`, ignorado pelo `.gitignore` do app.

## Key Decisions

- `id_prefix = "FM-1_4796"` provisório (188 identidades conhecidas conferidas; nenhuma colisão).
- Toolchain e SDK ficam em `$HOME`, fora do repositório e do submódulo.
- O Python do sistema basta para os builds de host e alvo; `.venv` do fm1-base não foi necessário.

## Skill Audit

`/embedded-systems` invocada antes da tarefa 3 ✓. As outras skills exigidas são das fases 2, 4 e 5.

## Open Items Found

- SPECIAL-FLOWS diz "FTZ conforme a FPU do pi32v2 (a verificar na fase 1)". O build confirma FPU só de precisão simples ("no soft-double routines"). O comportamento de denormais ainda não foi verificado e fica para o plano de host da fase 2 ou para depois do M0.
- Escolha final do `id_prefix` antes do primeiro lançamento público.

## Next

Fase 1 continua: 01-02 (script de backup só por cabo, executado por Carlos) e 01-03 (leitura pelo Pico + checklist do M0). Ambos dependem das perguntas abertas 1, 2, 3 e 5 de CONTEXT.md.
