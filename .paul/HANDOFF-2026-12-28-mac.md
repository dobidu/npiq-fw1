# Handoff 2026-12-28 — continuar no MacBook (08-01, sessão no aparelho)

## Onde parou

- **08-01 APPLY.**
  - Tasks 1 e 2 feitas.
  - Task 3: verificação toda verde. Mutações: 11 de 24 scripts rodaram, todas pegas. Falta de `mutate_live_tape.py`
    em diante; roda no WSL.
  - Commit e push feitos.
- **No FM-1 está instalada a build de medição 08-01** (sha256 `2d334204…`). O 07-08 (`fa16c89f…`) está na pasta
  privada do Windows, `npiq-private\m0\npiq-07-08.fwsc`.
- **Sessão no aparelho** (`docs/DEVICE-TEST-08-01.md`): passos 0, 1 e 2 feitos. Leituras de idle e demo boas
  (EVIDENCE, "First device session").
- **No `worst 1`** a ferramenta travou no PC e o Ctrl+C não respondeu. O painel do FM-1 seguia respondendo. Causa
  provável: enxurrada de MIDI out no W1.
- **`npiq_perf.py` corrigido, ainda sem teste no aparelho.** Esvaziar a fila tem prazo, o envio tem prazo de 3 s
  (o processo sai sozinho), e `read` mostra só as linhas do npiq.
- **O FM-1 pode ainda estar no W1.** Desligar e ligar acaba com o estado (ele só existe na RAM).

## No Mac (Apple Silicon)

1. **Código:**
   ```sh
   git clone https://github.com/dobidu/npiq-fw1.git
   cd npiq-fw1
   git checkout phase-1-recon
   ```
   Se o clone já existir: `git pull`.
2. **Python:**
   ```sh
   python3 -m venv ~/npiq-private/venv
   ~/npiq-private/venv/bin/pip install mido python-rtmidi
   ```
3. **Ferramentas e dados.** Rode tudo de dentro do repositório.
   - `tools/device/npiq_perf.py` acha `platform/fm1-base/tools/fm1ports.py` sozinho.
   - A lista do AC-20 está versionada em `tools/device/ref/midi_expect-08-01.csv`, com sha `b4d4cb31…` (igual a
     `build/device/midi_expect.csv`).
4. **Comandos.** No macOS as portas CoreMIDI não levam número no fim. Use `python` do venv. Exemplo:
   ```sh
   ~/npiq-private/venv/bin/python tools/device/npiq_perf.py read
   ```
5. **Instalar ou voltar o pacote do Mac: não testado.** `fm1_install.py` usa as mesmas portas (`fm1ports`). Os
   arquivos `.fwsc` estão só no Windows e não vão para o git. Se a volta para o 07-08 tiver que ser feita do Mac,
   copie `npiq-07-08.fwsc` por meio privado e confira o sha antes. **Toda WRITE no aparelho continua precisando da
   confirmação do Carlos.**
6. **A build do aparelho (toolchain JieLi) só roda no WSL.** O Mac serve para as medições e as ferramentas.

## Próximos passos

1. Desligar e ligar o FM-1 (sai do W1). Rodar `npiq_perf.py read`.
2. Teste com o corretivo:
   - `worst 1`, esperar 5 s, `reset`, esperar 60 s, `read`.
   - Se travar de novo, o processo sai sozinho em 3 s com `FAIL the MIDI send did not come back`.
     - Nesse caso o FM-1 não está aceitando o USB-MIDI sob o W1, e é decisão de plano. Opções:
       - (a) estados W sem MIDI out;
       - (b) o MIDI out limitado;
       - (c) medir o W pelo painel e ler só depois de `demo`.
     - Trazer o resultado para decidir.
   - Responder também se no W1 o som saía limpo e se a tela estava atualizando (`ui bands 0` no demo).
3. Seguir `docs/DEVICE-TEST-08-01.md` a partir do passo 3, com os comandos em sintaxe sh. Para o AC-20, usar
   `--expect tools/device/ref/midi_expect-08-01.csv`.
4. Notas e CSVs em `~/npiq-private/…`, nunca no repositório. Trazer de volta colando no chat.
5. No WSL: rodar as mutações restantes, decidir o MIDI out nos estados W, e então `/paul:unify` do 08-01.
