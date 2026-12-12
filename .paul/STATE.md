---
description: "npiq FW-1 — current position and accumulated context"
type: ProjectState
about: "npiq FW-1"
---

# Project State

## Project Reference

See: .paul/PROJECT.md (updated 2026-12-12)

**Core value:** Um instrumento em que o que se toca é o afastamento da grade — DRAG, JITTER, RICOCHET, TUNING, DRIFT, WEAR — medido, visível e tocável.
**Current focus:** Fase 1 — Reconhecimento e segurança (01-01 concluído)

## Current Position

Milestone: v0.1 Initial Release
Phase: 1 of 8 (Reconhecimento e segurança) — In progress (1 of 3 plans)
Plan: 01-02 APPLY paused at checkpoint (Carlos: backup real [leitura]); 01-03 APPLY tasks 1–2 done (host), paused at checkpoint (Carlos: Pico [leitura])
Status: APPLY 01-02 paused at human-action checkpoint
Last activity: 2026-12-12 — committed on branch phase-1-recon, pushed to private github.com/dobidu/npiq-fw1; 01-03 host part applied (official UF2 hash-checked, RECOVERY hardware-key section, docs/M0-CHECKLIST.md)

Progress:
- Milestone: [░░░░░░░░░░] 0%
- Phase 1: [███░░░░░░░] 33%

## Loop Position

Current loop state:
```
PLAN ──▶ APPLY ──▶ UNIFY
  ✓        ◐        ○     [01-02 and 01-03: APPLY paused at checkpoints]
```

## Accumulated Context

### Decisions
- Base aberta da cena; FM1 Open SDK descartado; GPL-3.0-only; C99 host-first; um núcleo (PROJECT.md › Key Decisions)
- Nada é gravado no aparelho antes do M0; passos que tocam o aparelho marcados [M0]
- Numeração PAUL 1–8 = HANDOFF 00–07 (ROADMAP.md)
- Base fm1-base + felucca-bsp; MPL-2.0 admitida; bloco 256; DSP em float + regra mul64; Unbricker primário (CONTEXT.md fase 1)
- Unidade de Carlos: flash 0xB36014, tela nova, softkey funciona, firmware de fábrica V15 (FM-1_015, 2026-12-12)
- Ferramentas de leitura rodam no Windows nativo (venv em C:\Users\carlo\npiq-private); backup precisa de admin (UAC)
- 2026-12-12: Enterprise audit on 01-01-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 1 | Plan strengthened (varredura de tooling, .gitignore amplo, avisos MPL, EVIDENCE.md)

- 2026-12-12: 01-01 APPLY: desvios D1 (hash GPL do audit errado), D2 (toolchain à mão em ~/.jieli, sem setup_toolchain.sh), D3 (basic.txt sem BLE) | Phase 1 | ver 01-01-SUMMARY.md
- id_prefix provisório FM-1_4796 (docs/BUILDING.md)
- 2026-12-12: "do as much as you can for 6h" (Carlos, antes de dormir) tomado como aprovação para as tarefas só-host de 01-02; checkpoints de aparelho e a decisão do M0 continuam com Carlos | Phase 1 | 01-02 parado no checkpoint
- 2026-12-12: Carlos aprovou adiantar a parte de host de 01-03 antes do UNIFY de 01-02 (desvio D1 de 01-03); UF2 oficial v0.1.0 em vez de build local (D2)
- Repositório: branch phase-1-recon, remoto privado github.com/dobidu/npiq-fw1; .claude/ e .serena/ ignorados
- Backup por cabo: wrapper tools/recovery/backup_unit.py em volta do MvaveFM1Unbricker 331f848c (allowlist backup/extract); roteiro docs/RECOVERY.md

### Deferred Issues
- Denormais/FTZ na FPU do pi32v2: não verificados (SPECIAL-FLOWS); FPU só simples confirmada pelo build
- id_prefix definitivo antes do primeiro lançamento público

### Blockers/Concerns
- Firmware do Transporter limita escrita a 0x4000–0x92FFF mas não confere o ID da flash; só fm1t.py write confere. Nunca usar write/selftest-write/ramrun/runapp nem o web app
- Decisões abertas para Carlos: HANDOFF §12
- FM-1 Transporter recusa flash 0xB36014 (confirmada na unidade): Pico só lê
- Dumps de flash contêm dados de fábrica da unidade: privados, nunca no git
- [M0] Primeira instalação: objetos do template em 0xFC000 (globals Felucca, apagada de fábrica — sem perda) e 0xDC000/0xDE000 + atualizador 0xE0000–0xE4FFF (dentro do VM de configurações do V15 0x93000–0xE8FFF). Volta ao oficial = restore --verify-v15 + repair-settings --factory <dump próprio>. Corrigido 2026-12-12 (antes dizia que 0xFC000 era área de fábrica)
- fm1-base permite 396 MHz (cpu_clock = 396); HANDOFF assume 360 MHz. Decidir na fase 2

## Session Continuity

Last session: 2026-12-12 03:40
Stopped at: checkpoints de 01-02 (backup por cabo) e 01-03 (Pico em leitura)
Next action: Carlos roda, em PowerShell de administrador, `powershell -ExecutionPolicy Bypass -File $HOME\npiq-private\scripts\backup_windows.ps1 -Secondary E:\fm1-backups` (passos 0–1 já feitos por Claude; a 1ª tentativa elevada foi cancelada no UAC), desliga/liga o FM-1 e avisa; depois a seção Hardware key (Pico) e cola info/dump/compare; Claude fecha 01-02 (tarefa 3 + UNIFY), depois 01-03 (AC-3, checklist) e Carlos decide o M0
Resume file: .paul/phases/01-reconhecimento-e-seguranca/01-02-PLAN.md

---
*STATE.md — Updated after every significant action*
