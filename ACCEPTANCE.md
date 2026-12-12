# ACCEPTANCE — npiq FW-1

Critérios de aceite iniciais, migrados de `HANDOFF.md` §8 (v0.8). Texto literal; acrescentadas só as marcas de bloqueio.

**[M0]** = a verificação exige o aparelho; bloqueada até o portão M0. O que pode ser verificado no host antes disso está indicado.
Fases citadas usam a numeração do HANDOFF (00–07); ver correspondência em `.paul/ROADMAP.md`.

---

- **AC-01 Recuperação.** **[M0]** Dado um FM-1 com o firmware oficial, quando o npiq FW-1 é instalado e depois o retorno ao oficial é executado, então o aparelho volta a funcionar com o firmware oficial. Pré-condições do primeiro flash: dump completo do flash de fábrica guardado e verificado; chave de hardware (Raspberry Pi Pico com FM-1 Transporter — só leitura com a flash 0xB36014 —, ESP32-S3 ou atualizador JieLi) em mãos e testada em leitura; restauração pelo MvaveFM1Unbricker (aceita 0x856014 e 0xB36014). Retorno ao oficial = `full-restore --image` com o dump próprio da unidade, depois de um `--plan-only` que mostre `head unchanged`. *(atualizado 2026-12-12)*
- **AC-02 Determinismo.** Dado um projeto e uma semente fixos, quando o `host/` renderiza N compassos duas vezes, então os dois WAVs são idênticos bit a bit e batem com o golden file.
- **AC-03 Independência de bloco.** Dado o mesmo projeto, quando renderizado com tamanhos de bloco diferentes, então a saída é idêntica (ou difere abaixo de um limiar documentado).
- **AC-04 DRAG.** Dado DRAG de +X ms na caixa, quando o padrão toca, então cada ataque da caixa no render está deslocado X ms ± 1 amostra em relação à grade, e o bumbo permanece na grade.
- **AC-05 JITTER repetível.** Dado JITTER > 0 com semente fixa, quando o padrão dá duas voltas, então os deslocamentos da segunda volta são iguais aos da primeira; com semente livre, diferem.
- **AC-06 RICOCHET.** Dado um passo RICOCHET com restituição r, quando disparado, então os intervalos entre repetições formam progressão geométrica de razão r (± 1 amostra) e a intensidade decai monotonicamente.
- **AC-07 Polimetria.** Dadas trilhas de 16 e 5 passos, quando tocam 80 passos, então voltam a coincidir no passo 80 e não antes.
- **AC-08 TUNING.** Dada uma tabela com +N cents em uma classe de altura, quando essa nota soa, então a fundamental medida no render está a N cents (± 1) do 12-TET, em todas as oitavas.
- **AC-09 Orçamento de CPU.** **[M0]** Dado o pior caso definido (todas as trilhas, polifonia máxima, WEAR e eco no máximo), quando medido no aparelho, então a carga fica abaixo do teto fixado na Fase 01 e não há underrun em 30 minutos.
- **AC-10 Thread de áudio limpa.** Dado o código alcançável a partir do callback de áudio, quando auditado, então não há alocação, lock, I/O nem acesso a flash.
- **AC-11 Save seguro.** **[M0]** (a parte de host com driver simulado não depende do M0) Dado um projeto salvo, quando o aparelho é desligado e religado, então o projeto recarrega idêntico, nas duas variantes de flash (a que não estiver disponível fisicamente é coberta por teste de host com o driver simulado).
- **AC-12 Sem menu no palco.** **[M0]** (pode ser ensaiado antes no emulador) Dada a tela de performance, quando Carlos quer mutar trilha, trocar SCENE, mexer nos três desvios, disparar glitch e acionar PUMP, então consegue sem entrar em nenhuma página de edição.

- **AC-13 Resíduo legível.** Dado DRAG de +20 ms na caixa e LENS em ±25 ms, quando o STAGE é renderizado no simulador, então o ponto da caixa está 14 px (± 1) abaixo da ZERO-LINE, e o do bumbo sobre ela.
- **AC-14 Texto de palco.** Dada qualquer tela, quando renderizada, então todo rótulo tem altura-x ≥ 8 px, todo valor em edição ≥ 24 px, e o contraste do texto contra o fundo é ≥ 7:1.
- **AC-15 Medida não derrete.** Dado WEAR em 100 %, quando a tela é renderizada, então os pixels de texto, retícula e ZERO-LINE são idênticos aos do render com WEAR em 0 %.
- **AC-16 Orçamento de tela.** **[M0]** Dado o pior caso de animação, quando medido no aparelho, então nenhum ciclo de interface envia mais de duas bandas (exceto troca de tela) e não há underrun de áudio.
- **AC-17 Legenda de LAYER.** Dado qualquer botão com LAYER, quando segurado por 300 ms, então a tela lista apenas as teclas que agem, e os LEDs acesos coincidem com essa lista.
- **AC-18 Cor não é a única pista.** Dado o STAGE convertido para tons de cinza, quando comparadas as quatro faixas e os estados de passo (cheio, meio, vazado, mudo), então todos continuam distinguíveis por posição e forma.
- **AC-19 Sem estrobo.** Dado qualquer nível de WEAR, quando a interface anima, então nenhuma área maior que uma banda muda de luminância mais de 3 vezes por segundo; com CLEAN SCREEN ligada, o desgaste visual é zero.
- **AC-20 Microtiming no MIDI.** **[M0]** Dado um padrão com DRAG e JITTER, quando gravado no computador via USB-MIDI, então o instante de cada nota difere do render de host em no máximo 1 ms.
- **AC-21 Mesma tela em todo lugar.** **[M0]** Dado o mesmo estado, quando renderizado no simulador de host e capturado do aparelho, então as imagens são idênticas.

- **AC-22 Figura com régua.** Dada qualquer tela de detalhe com figura, quando um knob gira uma unidade, então a parte correspondente da figura se desloca de forma mensurável no render, a escala está desenhada, e o valor com unidade aparece na banda de knobs.
- **AC-23 Vermelho reservado.** Dado qualquer render de qualquer tela, quando não há gravação nem trava por passo ativa, então nenhum pixel é vermelho.
- **AC-24 Pictogramas fixos.** Dados dois estados quaisquer do aparelho, quando a banda de status é renderizada, então cada pictograma ocupa as mesmas coordenadas nos dois renders.

- **AC-25 Inglês.** Dado o binário e todos os renders de referência, quando inspecionados, então toda string visível está em inglês, em minúsculas, e pertence à lista de rótulos aprovada em `ui/strings.h`.

---

## Portão M1 (HANDOFF §7)

**[M0]** Uma batida de 4 trilhas com DRAG, JITTER e RICOCHET toca no aparelho, sem falha de áudio, e Carlos julga de ouvido que o balanço está certo. Se o hardware não sustentar isso, o projeto é repensado antes de gastar em motores e efeitos.
