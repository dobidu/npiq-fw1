# Specialized Flows

**Project:** npiq FW-1
**Created:** 2026-12-12
**Last Updated:** 2026-12-12

Fonte: HANDOFF.md §11.9. Números de fase são os do PAUL (1–8); fase PAUL N = fase HANDOFF N−1 (ver `.paul/ROADMAP.md`).

---

## Project-Level Dependencies

| Work Type | Skill/Command | Priority | When Required | Notes |
|-----------|---------------|----------|---------------|-------|
| Implementação de DSP em `core/` | /dsp-implementer | required | Antes de APPLY em qualquer plano que toque `core/` | Saída em C99 puro, sem SDK, sem JUCE (adaptar o padrão objeto DSP puro + testes) |
| Código alcançável pelo callback de áudio | /rt-safety-reviewer | required | Antes de APPLY em qualquer plano que toque `core/` | Base para AC-10; callback = interrupção de meio-buffer do DMA |
| Não linearidades e osciladores | /aliasing-auditor | required | Antes de fechar as fases de PITCH/SOUND (4) e SIGNAL (5) | Saturação, bitcrush, FM com feedback alto; aliasing restante tem de ser escolha |
| Harness de testes de host | /plugin-test-harness | required | Fase 2 | Só as partes de host: golden files, testes de propriedade, contador de alocações, CI. Sem pluginval/auval/VST3/CLAP |
| Leitura de artigos técnicos | /paper-to-plugin-scout | optional | Quando um paper entrar como insumo (groove/microtiming, FDN, ADAA etc.) | Avaliar viabilidade no AC791N, não em plugin desktop |
| Desenho e crítica das telas | /impeccable | optional | Ao projetar ou revisar STAGE, TIME, PITCH, SIGNAL, SOUND, SETUP | Respeitar HANDOFF §5.5: 240×240, RGB565, vermelho reservado, fonte npiq |
| Camada de plataforma: ISR, DMA, periféricos, flash, pilha | /embedded-systems | required | Antes de APPLY em qualquer plano que toque `platform/` | `jeffallan/claude-skills` (MIT), instalada em 2026-12-12. Exemplos são STM32/FreeRTOS: aproveitar as regras (ISR curta, `volatile`, seção crítica, orçamento de RAM/flash, watchdog), não o código; o alvo é JieLi pi32v2 sem RTOS garantido |
| Regras de visualização do resíduo | /dataviz | optional | Ao definir LANE, LENS, ZERO-LINE, halos e estados de ponto | Cor nunca é a única pista (AC-18) |

### Adaptação das skills de áudio ao alvo

As quatro skills de áudio foram escritas para plugins desktop C++/JUCE. No npiq FW-1 valem os procedimentos, com estas trocas:

| Skill diz | No npiq FW-1 |
|-----------|--------------|
| C++/JUCE, `Module.h/.cpp`, adaptador `AudioProcessor`/CLAP, Catch2 | C99 puro em `core/` (`module.h/.c`); o "adaptador" é `platform/`; testes em C (framework a escolher na fase 2) |
| `prepare()` aloca | Toda memória é estática ou vem de arena fixa definida no boot; `prepare()` só calcula coeficientes |
| `processBlock`/`process` como ponto de entrada | Ponto de entrada = render chamado pela interrupção de meio-buffer do DMA (128 ou 256 quadros a 44.118 Hz) |
| `std::atomic`, FIFO SPSC, `ScopedNoDenormals` | Variáveis `volatile` de palavra única ou FIFO SPSC em C; FTZ conforme a FPU do pi32v2 (a verificar na fase 1) |
| `double` para estado de IIR de alto Q | FPU só de precisão simples: `double` é emulado e caro; justificar cada uso ou usar estruturas robustas em `float` (TPT/SVF) |
| Golden files nunca bit-exatos entre plataformas | AC-02 exige bit a bit no mesmo binário de host; entre host e alvo, tolerância declarada |
| Fs 44,1/48/96 kHz; oversampling como opção | Fs fixa 44.118 Hz; custo medido em ciclos por amostra (≈ 8.160 de orçamento total, a verificar) |
| pluginval, auval, VST3/CLAP validator, codesign, notarização | Não se aplicam. CI = testes de host + build do alvo com JieLi clang 4.0.1 |
| Base de referência `10`–`21`, `99` citada nas regras | **Não está no disco.** Citar a regra pelo procedimento da skill e pela fonte primária; registrar como pendência até a base ser instalada |

**Priority Legend:**
- `required` - Gap documented if not invoked during UNIFY
- `optional` - Informational only, no gap logged

---

## Phase Overrides

| Phase | Additional Skills | Notes |
|-------|-------------------|-------|
| 1 Reconhecimento e segurança | /embedded-systems | Leitura do HAL da base candidata, modelo de interrupções, toolchain |
| 2 Esqueleto host-first | /plugin-test-harness, /embedded-systems | Golden files, determinismo (AC-02), independência de bloco (AC-03); tom de teste, teclas, LEDs e tela no aparelho [M0] |
| 4 FM, CLOUD e desvio de tom | /aliasing-auditor | Antes de fechar a fase |
| 5 Desvio de sinal | /aliasing-auditor | Antes de fechar a fase |
| 8 Endurecimento e 1.0 | /rt-safety-reviewer, /aliasing-auditor | Auditorias finais RT e de aliasing (HANDOFF §7) |

---

## Templates & Assets

| Asset Type | Location | When Used |
|------------|----------|-----------|
| Fonte do projeto | `HANDOFF.md` | Todo PLAN |
| Critérios de aceite | `ACCEPTANCE.md` | Todo PLAN e UNIFY |
| Strings de interface | `ui/strings.h` (a criar) | Todo plano que toque `ui/` |

---

## Verification Checklist

During UNIFY, confirm:
- [ ] Required skills were invoked for matching work types
- [ ] Gaps documented in STATE.md Deviations section
- [ ] Patterns updated if intentional deviation is now standard

### Skill Audit Template

| Expected Skill | Invoked? | Gap? | Notes |
|----------------|----------|------|-------|
| /dsp-implementer | ✓/○ | Yes/- | |
| /rt-safety-reviewer | ✓/○ | Yes/- | |
| /embedded-systems | ✓/○ | Yes/- | |
| /aliasing-auditor | ✓/○ | Yes/- | |
| /plugin-test-harness | ✓/○ | Yes/- | |

---

## Amendment History

| Date | Change | Reason |
|------|--------|--------|
| 2026-12-12 | Initial creation | Project setup (HANDOFF §11.9) |
| 2026-12-12 | + /embedded-systems (required em `platform/`); tabela de adaptação das skills de áudio | `/paul:flows`: skills de áudio só cobrem plugin desktop; base `10`–`21` ausente |

---

*Generated by `/paul:init`*
*Reference: @references/specialized-workflow-integration.md*

## Emulator smoke run (Carlos, 2026-12-19, plan 04-05)

A plan that changes `app/` or `platform/` runs `make app-device` then `make emu-smoke` before it closes and
puts the output in its EVIDENCE. Non-gating: a failure is a finding for the plan's checkpoint. See docs/EMULATOR.md.
