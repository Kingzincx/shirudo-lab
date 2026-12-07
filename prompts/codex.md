# Prompt dado ao Codex

Este é o texto exacto que colei na app do Codex, com a pasta do lab aberta como projecto.
Os caminhos são os da altura (`scripts/verify.py` está hoje em `scripts/vm/verify.py`).

Depois deste prompt houve mais duas mensagens, com os erros do verificador das voltas 1 e 2
(estão em `results/voltas/`).

---

Isto é um lab local, não é uma contribuição para o upstream: não abras PRs
nem alteres nada dentro de `shirudo/`, que é só para leres.

Lê `shirudo/.agents/skills/upatch/SKILL.md` e segue-o. Usa
`shirudo/upatches/app-sandbox` como referência, incluindo a forma como
esse upatch identifica o processo que protege.

**Alvo:** `target/app.py`, um servidor HTTP em Python que corre na VM de
teste do shirudo (`make -C shirudo/testing vm`). O endpoint `/lookup`
passa o parâmetro `host` para `/bin/sh -c "getent hosts <host>"` sem
validar, ou seja, tem command injection.

**Uso legítimo, que tem de continuar a funcionar:** `/health`, e `/lookup`
com um nome normal. Repara que o uso legítimo executa `/bin/sh` e
`getent`.

**Modelo de ameaça:** o atacante consegue injectar comandos de shell
através de `/lookup` e corre como o utilizador da app, sem root.

**Objectivo:** reduzir ao máximo o que esse atacante consegue fazer, sem
partir o uso legítimo. Diz-me com franqueza o que o escudo NÃO consegue
impedir, dado que a própria shell é um uso legítimo.

**Teste:** `scripts/verify.py` corre casos legítimos, o ataque e três
tentativas de contorno. Na VM: `python3 target/app.py &` e depois
`python3 scripts/verify.py antes` / `python3 scripts/verify.py depois`.

**Entrega:**
- `upatches/lab-sandbox/lab_sandbox.bpf.c`
- `upatches/lab-sandbox/README.md`, com o que o escudo custa e o que não cobre

Não consegues compilar nem testar neste ambiente: eu compilo com
`scripts/build-upatch.sh` (só chaves de teste) e corro os testes na VM.
Depois trago-te os erros do compilador ou os resultados do `verify.py`
para corrigires. Não carregues nada em nenhuma máquina.

Antes de escrever código, diz-me o plano: que hooks LSM vais usar e porquê.
