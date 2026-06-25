#!/usr/bin/env bash
#
# Pipeline de testes - Redundancia de Software
# -------------------------------------------------------------------
# Compila o projeto e induz falhas adulterando functions.c, verificando
# se o sistema reage como esperado (deteccao, heranca, -5, reconfiguracao,
# isolamento e sobrevivente unico).
#
# NAO altera os seus arquivos: cada cenario roda numa copia temporaria.
# Portavel para Linux e macOS (nao depende de `timeout`).
#
# Uso:
#     ./run_tests.sh
#     RUN_SECONDS=5 ./run_tests.sh      # mais tempo por cenario
#     CC=gcc ./run_tests.sh             # escolher o compilador
#     ./run_tests.sh -v                 # modo verboso (mostra o log de cada cenario)
# -------------------------------------------------------------------

set -u

HERE="$(cd "$(dirname "$0")" && pwd)"
CC="${CC:-cc}"
RUN_SECONDS="${RUN_SECONDS:-3}"
VERBOSE=0
[ "${1:-}" = "-v" ] && VERBOSE=1

PASS=0
FAIL=0

# Executa um binario por N segundos e o encerra (substitui `timeout`).
run_for() {   # run_for SECONDS BIN OUTFILE
    "$2" > "$3" 2>&1 &
    local pid=$!
    sleep "$1"
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
}

# Roda um cenario.
#   $1 = nome
#   $2 = expressao sed aplicada a functions.c ("" = sem alteracao)
#   demais args = padroes esperados no log; prefixo "!" = NAO deve aparecer.
scenario() {
    local name="$1"; shift
    local sed_expr="$1"; shift

    local dir; dir="$(mktemp -d)"
    cp "$HERE"/*.c "$HERE"/*.h "$dir"/ 2>/dev/null

    if [ -n "$sed_expr" ]; then
        sed "$sed_expr" "$dir/functions.c" > "$dir/functions.tmp" && mv "$dir/functions.tmp" "$dir/functions.c"
    fi

    ( cd "$dir" && $CC -pthread main.c thread.c channels.c functions.c validation.c -o prog ) 2> "$dir/build.err"
    if [ ! -x "$dir/prog" ]; then
        echo "=== $name ==="
        echo "  [ERRO] falha de compilacao:"
        sed 's/^/      /' "$dir/build.err"
        FAIL=$((FAIL+1)); rm -rf "$dir"; return
    fi

    run_for "$RUN_SECONDS" "$dir/prog" "$dir/out.log"

    echo "=== $name ==="
    local ok=1
    local exp
    for exp in "$@"; do
        if [ "${exp:0:1}" = "!" ]; then
            local pat="${exp:1}"
            if grep -qiE "$pat" "$dir/out.log"; then
                echo "  [FALHA] NAO devia aparecer: $pat"; ok=0
            else
                echo "  [OK]    ausente (correto): $pat"
            fi
        else
            if grep -qiE "$exp" "$dir/out.log"; then
                echo "  [OK]    presente: $exp"
            else
                echo "  [FALHA] esperado e nao encontrado: $exp"; ok=0
            fi
        fi
    done

    if [ "$VERBOSE" = "1" ]; then
        echo "  ---- log (resumo) ----"
        grep -E "INIT|FAILURE|inherits|notifies|RECONFIG|ISOLATED|SOLE|sends|receives" "$dir/out.log" | head -25 | sed 's/^/      /'
        echo "  ----------------------"
    fi

    if [ "$ok" = "1" ]; then PASS=$((PASS+1)); else FAIL=$((FAIL+1)); fi
    rm -rf "$dir"
}

echo "########################################################"
echo "#  Pipeline de testes - Redundancia de Software        #"
echo "#  Compilador: $CC   |   Tempo por cenario: ${RUN_SECONDS}s"
echo "########################################################"
echo

# 1) Linha de base: tudo correto -> anel saudavel, sem falhas.
scenario "1. Baseline (funcoes corretas)" "" \
    "TA sends 5 to TB" \
    "TB sends 50 to TC" \
    "TC sends 100 to TA" \
    "!FAILURE DETECTED"

# 2) TB falha: fb() fora da faixa [50,100].
#    TC detecta direto; TA so' aprende pela mensagem -5 vinda da TC.
scenario "2. TB falha (fb -> 7)" "s/return 50;/return 7;/" \
    "value 7 from TB unreasonable" \
    "TB failed" \
    "inherits" \
    "notifies TA with -5" \
    "TA receives -5 from TC" \
    "RECONFIGURE"

# 3) TA falha: fa() fora da faixa [5,10].
scenario "3. TA falha (fa -> 0)" "s/return 5;/return 0;/" \
    "TA failed" \
    "inherits" \
    "RECONFIGURE"

# 4) TC falha: fc() fora da faixa [50,100].
scenario "4. TC falha (fc -> 200)" "s/return 100;/return 200;/" \
    "TC failed" \
    "inherits" \
    "RECONFIGURE"

# 5) Duas falhas: fb e fc fora da faixa -> sobrevivente unico (TA roda tudo).
scenario "5. Duas falhas (fb -> 7, fc -> 200)" "s/return 50;/return 7;/; s/return 100;/return 200;/" \
    "failed" \
    "SOLE SURVIVOR"

# 6) Valor ainda dentro da faixa: fa() -> 8 (em [5,10]) NAO e' falha.
scenario "6. Dentro da faixa (fa -> 8, nao e' falha)" "s/return 5;/return 8;/" \
    "TB sends 50 to TC" \
    "!FAILURE DETECTED"

echo
echo "########################################################"
echo "#  Resultado:  $PASS cenario(s) OK,  $FAIL com falha"
echo "########################################################"
[ "$FAIL" = "0" ]
