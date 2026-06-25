# Redundancia de Software - build
CC      = cc
CFLAGS  = -Wall -Wextra -pthread
SRC     = main.c thread.c channels.c functions.c validation.c
BIN     = redundancy

all: $(BIN)

$(BIN): $(SRC) channels.h thread.h functions.h validation.h
	$(CC) $(CFLAGS) $(SRC) -o $(BIN)

run: $(BIN)
	./$(BIN)

# Pipeline de testes: induz falhas e verifica a resposta do sistema.
test:
	./run_tests.sh

clean:
	rm -f $(BIN)

.PHONY: all run test clean
