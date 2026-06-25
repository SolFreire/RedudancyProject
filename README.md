# Redundância de Software

**Projeto de Software de Tempo-Real** — Departamento de Telemática · Prof. Paulo Régis
Projeto de Laboratório para Nota — *Redundância de software*

🌐 **Idioma:** **Português** · [English](README.en.md)

Programa concorrente em C que garante confiabilidade por **redundância de software**: três threads (`TA`, `TB`, `TC`) executam funções periódicas e se cobrem mutuamente. A falha de uma thread é detectada por **teste de razoabilidade** sobre os valores trocados por canais, e o sistema se reconfigura automaticamente para manter todas as funções em execução — tolerando a falha de **até duas** threads.

---

## 1. Especificação

Cada thread possui uma **função ativa** que executa periodicamente e as funções das concorrentes como **inativas**, ativadas apenas em caso de falha:

| Thread | Função ativa | Retorno correto | Faixa de razoabilidade no recebimento |
|:------:|:------------:|:---------------:|:-------------------------------------:|
| `TA`   | `fa()`       | `5`             | valor recebido de `TA` ∈ **[5, 10]**   |
| `TB`   | `fb()`       | `50`            | valor recebido de `TB` ∈ **[50, 100]** |
| `TC`   | `fc()`       | `100`           | valor recebido de `TC` ∈ **[50, 100]** |

Regras implementadas (conforme o enunciado):

1. **Funções esperadas e faixas** — ver tabela acima.
2. **Cobertura na falha** — se `TA` falha, `TB` passa a executar `fa()` e `fb()`; se `TB` falha, `TC` executa `fb()` e `fc()`; se `TC` falha, `TA` executa `fa()` e `fc()`.
3. **Até duas threads podem falhar** — a thread restante executa **todas** as funções (`fa`, `fb`, `fc`) periodicamente.
4. **Comunicação por canais** — `send_message`/`receive_message` (equivalentes a `send_mess_async`/`receive_mess`).
5. **Sentido horário** — com todas corretas, a comunicação segue `TA → TB → TC → TA → …`.
6. **Isolamento da falha** — uma thread detectada como falha não envia nem recebe mensagens.
7. **Notificação única** — quem detecta a falha avisa a sucessora **uma única vez** com o código de erro **`-5`**.
8. **Início** — o primeiro envio por canal parte de `TA`.

---

## 2. Arquitetura

```
main.c        Cria os 6 canais e as 3 threads; registra o estado e dá join.
thread.c/.h   Lógica do worker: anel de token, detecção, reconfiguração, herança de funções.
channels.c/.h Canal direcional (rendezvous de 1 posição) com mutex + variável de condição.
functions.c/.h Funções ativas fa()/fb()/fc().
validation.c/.h Teste de razoabilidade reasonable(sender_id, valor).
Makefile      Build e execução.
```

### Canais (diagrama de blocos)

São **seis canais direcionais**, um por seta do diagrama. A nomenclatura é `<origem><destino>`:

```
        Canal AB →                 ┌───────────── Canal BC ─────────────┐
   TA ───────────────► TB          ▼                                    │
   ▲   ◄─────────────── │      ... TC envia/recebe ...                  │
   │      Canal BA      │                                               │
   │                    └──────────── usados após falha ───────────────┘
   └── Canal CA ◄── TC ◄── Canal CB / Canal AC (reverso) ──►

   Anel horário (normal):   AB, BC, CA
   Canais reversos (falha): BA, CB, AC
```

Internamente os canais ficam numa matriz `CH[origem][destino]` com índices `A=0, B=1, C=2`.

### Modelo de execução (token único)

Para respeitar a ordem horária (Regra 5) e o início por `TA` (Regra 8) **sem deadlock**, o sistema usa um **único token** circulando no anel:

- `TA` injeta o primeiro token (envia `fa()` para `TB`).
- A partir daí, **toda** thread faz: `receber → testar → encaminhar`.
- Como sempre há exatamente um token em trânsito, não ocorre o deadlock clássico do anel.

Cada thread **envia sempre o retorno da sua própria função** (a *função identidade*: `TA`→`fa`, `TB`→`fb`, `TC`→`fc`). O receptor valida pela faixa **do remetente** (`reasonable(sender_id, valor)`), o que mantém o teste correto mesmo após a reconfiguração do anel.

### Herança de funções

Cada função tem um "dono": a primeira thread **viva** encontrada no sentido horário a partir da sua origem (`owner_of`). Assim, quando uma thread morre, sua sucessora viva assume a função imediatamente, e o conjunto `{fa, fb, fc}` continua integralmente em execução. Se sobrar **uma só** thread, ela passa a ser dona das três (Regra 3).

### Conhecimento de falha (troca de mensagens pura)

Os **canais são o único estado compartilhado**. Não existe um vetor global de "quem está viva": cada thread mantém a **sua própria visão privada** (`int alive[3]` local), atualizada **exclusivamente** pelas mensagens que ela recebe — um valor não razoável detectado diretamente, ou um aviso `-5`. Consequência: a `TA` só fica sabendo da falha da `TB` porque a `TC` a comunicou pelo `Canal CA` (o `-5`); nenhuma thread "espia" a memória de outra. A thread defeituosa, por sua vez, não recebe aviso nenhum (Regra 6) e simplesmente fica bloqueada num `receive` — o modelo honesto de um *crash*.

---

## 3. Máquina de estados

| Estado | Gatilho | Comportamento |
|:------|:--------|:--------------|
| `[INIT]` | início | `TA` envia o primeiro valor por `Canal AB` (Regra 8). |
| **Anel horário** | todas vivas | Token circula `TA→TB→TC→TA`; cada uma executa sua função e encaminha o resultado. |
| `[FAILURE DETECTED]` | valor não razoável | A sucessora detecta a falha da predecessora, **herda** a função (Regra 2) e notifica a próxima com `-5` (Regra 7). |
| `[RECONFIGURE]` | recebimento de `-5` | A thread aprende qual falhou (só pela mensagem) e passa a comunicar **nos dois sentidos** com a sobrevivente. |
| *(thread falha)* | foi contornada pelas vivas | A defeituosa não recebe aviso (Regra 6) e fica bloqueada num `receive` — modela um *crash*. |
| `[SOLE SURVIVOR]` | 2 falhas | A única thread restante executa `fa`, `fb` e `fc` periodicamente, sem comunicação (Regras 3 e 6). |

> **Não há falha programada.** Uma thread só é considerada falha quando o valor que ela **realmente transmite** é julgado não razoável pelo receptor. Com as funções corretas, o anel roda saudável para sempre.

---

## 4. Detecção de erro

A detecção baseia-se no **teste de razoabilidade** dos valores recebidos por canal:

```c
int reasonable(char sender_id, int value)
{
    switch (sender_id)
    {
        case 'A': return (value >= 5  && value <= 10);   /* fa() */
        case 'B': return (value >= 50 && value <= 100);  /* fb() */
        case 'C': return (value >= 50 && value <= 100);  /* fc() */
        default:  return 0;
    }
}
```

A chave do teste é o **remetente** (e não o receptor): após a reconfiguração, uma thread passa a receber de outro predecessor, e a faixa correta acompanha quem produziu o valor.

---

## 5. Como testar a robustez (alterando `functions.c`)

Não existe falha simulada no código. A detecção é **guiada pelos valores reais** das funções, então para provocar uma falha basta fazer uma função retornar um valor **fora da faixa** de razoabilidade e recompilar. Edite `functions.c`:

```c
int fb(void)
{
    return 7;   /* valor adulterado: fora de [50,100] -> será detectado */
}
```

```bash
make clean && make run
```

O que acontece: `TB` envia `7` para `TC`; `TC` reprova no teste de razoabilidade, **detecta** a falha de `TB`, **herda** `fb()`, **notifica** `TA` com `-5`; `TA` **reconfigura** e passa a falar nos dois sentidos com `TC`; `TB` se **auto-isola**. Tudo automático.

Comportamento conforme o que você alterar:

- **Função correta** (`5`, `50`, `100`) → aceita; anel saudável.
- **Valor ainda dentro da faixa** (ex.: `fa()` retornar `8`, que está em `[5,10]`) → considerado razoável, **não** é falha (é assim que o enunciado define o teste).
- **Valor fora da faixa** → falha detectada e failover.
- **Duas funções fora da faixa** → duas falhas; a thread restante vira `[SOLE SURVIVOR]` e executa as três funções (Regra 3).

> A única constante de ajuste em `thread.c` é `PERIOD_US` (intervalo entre execuções periódicas).

---

## 6. Saída de exemplo

Trecho real de execução com `fb()` adulterada para `7` (normal → falha → reconfiguração):

```
[INIT]  TA sends 5 to TB via Canal AB   (initiates the ring, Rule 8)
   [exec] TA runs fa() -> 5
   [exec] TB runs fb() -> 7
   [exec] TC runs fc() -> 100
TB receives 5 from TA via Canal AB
TB sends 7 to TC via Canal BC
TC receives 7 from TB via Canal BC
[FAILURE DETECTED] TC finds value 7 from TB unreasonable -> TB failed
   TC inherits TB's function (will run it from now on)
   TC notifies TA with -5 via Canal CA (single failure notice, Rule 7)
   [exec] TC runs fb() -> 7
   [exec] TC runs fc() -> 100
TA receives -5 from TC via Canal CA
[RECONFIGURE] TA got -5 -> learns TB failed; now communicates both ways with TC
TA sends 5 to TC via Canal AC
TC receives 5 from TA via Canal AC
TC sends 100 to TA via Canal CA
TA receives 100 from TC via Canal CA
...
```

> O programa é um serviço de tempo-real: roda **indefinidamente**. Interrompa com **Ctrl+C**.

---

## 7. Como executar (por ambiente)

O projeto usa apenas a biblioteca padrão de C e **POSIX threads** (`pthread`).

### Pré-requisitos

- Um compilador C (`gcc` ou `clang`)
- `make` (opcional, mas recomendado)
- Suporte a POSIX threads (Linux/macOS já têm; no Windows, ver abaixo)

### Linux

```bash
# Com Makefile:
make            # compila
make run        # compila e executa
make clean      # remove o binário

# Ou manualmente:
cc -Wall -Wextra -pthread main.c thread.c channels.c functions.c validation.c -o redundancy
./redundancy
```

Se `gcc` não estiver instalado (Debian/Ubuntu):

```bash
sudo apt update && sudo apt install -y build-essential
```

### macOS

`clang` já vem com as *Command Line Tools*. O comando é idêntico ao do Linux:

```bash
xcode-select --install      # caso ainda não tenha o compilador
make run
# ou:
cc -Wall -Wextra -pthread main.c thread.c channels.c functions.c validation.c -o redundancy
./redundancy
```

### Windows

O código depende de `pthread`, que não é nativo do Windows. Há duas opções:

**Opção A — WSL (recomendada).** Instale o *Windows Subsystem for Linux* e siga as instruções de **Linux**:

```powershell
wsl --install        # PowerShell como administrador; reinicie se pedido
```

```bash
# já dentro do WSL:
sudo apt update && sudo apt install -y build-essential
make run
```

**Opção B — MSYS2 / MinGW-w64.** Instale o MSYS2 (https://www.msys2.org), abra o terminal *MSYS2 MinGW 64-bit* e:

```bash
pacman -S --needed mingw-w64-x86_64-gcc make
mingw32-make run
# ou compilando à mão:
gcc -Wall -Wextra -pthread main.c thread.c channels.c functions.c validation.c -o redundancy.exe
./redundancy.exe
```

### Parar a execução

Como o sistema roda continuamente, finalize com **Ctrl+C** no terminal.

---

## 8. Estrutura de arquivos

```
.
├── main.c            Inicialização (canais, threads) e join
├── thread.c / .h     Worker: anel de token, detecção, reconfiguração, herança
├── channels.c / .h   Canal direcional (mutex + condição)
├── functions.c / .h  fa() / fb() / fc()
├── validation.c / .h Teste de razoabilidade
├── Makefile          Build (make / make run / make clean)
└── README.md         Este arquivo (PT) · README.en.md (EN)
```
# RedudancyProject
