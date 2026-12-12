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
Plan: 01-02 APPLY in progress — tasks 1–2 done, stopped at checkpoint (Carlos: backup real [leitura]); 01-03 planned + audited
Status: APPLY 01-02 paused at human-action checkpoint
Last activity: 2026-12-12 — 01-01 closed; 01-02 and 01-03 planned and audited; 01-02 tasks 1–2 applied (wrapper + 17 mock tests)

Progress:
- Milestone: [░░░░░░░░░░] 0%
- Phase 1: [███░░░░░░░] 33%

## Loop Position

Current loop state:
```
PLAN ──▶ APPLY ──▶ UNIFY
  ✓        ◐        ○     [01-02: APPLY paused at checkpoint]
```

## Accumulated Context

### Decisions
- Base aberta da cena; FM1 Open SDK descartado; GPL-3.0-only; C99 host-first; um núcleo (PROJECT.md › Key Decisions)
- Nada é gravado no aparelho antes do M0; passos que tocam o aparelho marcados [M0]
- Numeração PAUL 1–8 = HANDOFF 00–07 (ROADMAP.md)
- Base fm1-base + felucca-bsp; MPL-2.0 admitida; bloco 256; DSP em float + regra mul64; Unbricker primário (CONTEXT.md fase 1)
- Unidade de Carlos: flash 0xB36014, tela nova, softkey funciona
- 2026-12-12: Enterprise audit on 01-01-PLAN.md. Applied 3 must-have, 6 strongly-recommended. Deferred 4. Verdict: conditionally acceptable → ready | Phase 1 | Plan strengthened (varredura de tooling, .gitignore amplo, avisos MPL, EVIDENCE.md)

- 2026-12-12: 01-01 APPLY: desvios D1 (hash GPL do audit errado), D2 (toolchain à mão em ~/.jieli, sem setup_toolchain.sh), D3 (basic.txt sem BLE) | Phase 1 | ver 01-01-SUMMARY.md
- id_prefix provisório FM-1_4796 (docs/BUILDING.md)
- 2026-12-12: "do as much as you can for 6h" (Carlos, antes de dormir) tomado como aprovação para as tarefas só-host de 01-02; checkpoints de aparelho e a decisão do M0 continuam com Carlos | Phase 1 | 01-02 parado no checkpoint
- Backup por cabo: wrapper tools/recovery/backup_unit.py em volta do MvaveFM1Unbricker 331f848c (allowlist backup/extract); roteiro docs/RECOVERY.md

### Deferred Issues
- Denormais/FTZ na FPU do pi32v2: não verificados (SPECIAL-FLOWS); FPU só simples confirmada pelo build
- id_prefix definitivo antes do primeiro lançamento público
- Nada commitado ainda: o repositório não tem commit; aguarda pedido de Carlos

### Blockers/Concerns
- Chave de hardware (Pico RP2040 + Transporter) a caminho — planos que tocam o aparelho bloqueados até M0
- Decisões abertas para Carlos: HANDOFF §12
- FM-1 Transporter recusa flash 0xB36014 (confirmada na unidade): Pico só lê
- Unidade em V15 ou V16? Muda o roteiro de retorno ao oficial (CONTEXT.md, pergunta 3)
- Dumps de flash contêm dados de fábrica da unidade: privados, nunca no git
- [M0] O template do fm1-base usa APP_STORE_MAP com 0xFC000 (área de configurações de fábrica): instalar qualquer app sobrescreve configurações; voltar ao oficial pode exigir repair-settings com o próprio dump. Ver .paul/phases/02-esqueleto-host-first/research/plataforma-host.md
- fm1-base permite 396 MHz (cpu_clock = 396); HANDOFF assume 360 MHz. Decidir na fase 2

## Session Continuity

Last session: 2026-12-12 03:40
Stopped at: 01-02 checkpoint — Carlos executa docs/RECOVERY.md passos 0–5
Next action: Carlos revisa 01-02/01-03 (planos + audits), roda o backup real por docs/RECOVERY.md e cola a saída; depois Claude conclui 01-02 (tarefa 3) e UNIFY
Resume file: .paul/phases/01-reconhecimento-e-seguranca/01-02-PLAN.md

---
*STATE.md — Updated after every significant action*
