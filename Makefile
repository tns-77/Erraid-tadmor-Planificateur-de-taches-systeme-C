CC=gcc
CFLAGS = -Wall -Wextra -g \
         -Isrc/Serialisation \
         -Isrc/erraid \
         -Isrc/tadmor

# ---- Sources communes (sérialisation) ----
SER_SRC = \
	src/Serialisation/Command.c \
	src/Serialisation/Timing.c \
	src/Serialisation/Arguments.c \
	src/Serialisation/String.c \
	src/Serialisation/integers.c

# ---- Démon ----
ERRAID_SRC = \
	src/erraid/Main.c \
	src/erraid/Erraid.c \
	src/erraid/Task.c \
	src/erraid/Exec_command.c \
	$(SER_SRC)

# ---- Client ----
TADMOR_SRC = \
	src/tadmor/Tadmor.c \
	$(SER_SRC)

# cible par défaut
all: erraid tadmor

# ---- Tests ----
test_string: Tests/test_string/test_string.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_string/test_string \
		Tests/test_string/test_string.c src/Serialisation/String.c

test_arguments: Tests/test_arguments/test_arguments.c src/Serialisation/Arguments.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_arguments/test_arguments \
		Tests/test_arguments/test_arguments.c \
		src/Serialisation/Arguments.c \
		src/Serialisation/String.c

test_timing: Tests/test_timing/test_timing.c src/Serialisation/Timing.c src/Serialisation/integers.c
	$(CC) $(CFLAGS) -o Tests/test_timing/test_timing \
		Tests/test_timing/test_timing.c \
		src/Serialisation/Timing.c \
		src/Serialisation/integers.c

test_command: Tests/test_command/test_command.c $(SER_SRC)
	$(CC) $(CFLAGS) -o Tests/test_command/test_command \
		Tests/test_command/test_command.c \
		$(SER_SRC)

test_erraid: Tests/test_erraid/test_erraid.c \
             src/erraid/Erraid.c \
             src/erraid/Task.c \
             src/erraid/Exec_command.c \
             $(SER_SRC)
	$(CC) $(CFLAGS) -o Tests/test_erraid/test_erraid \
		Tests/test_erraid/test_erraid.c \
		src/erraid/Erraid.c \
		src/erraid/Task.c \
		src/erraid/Exec_command.c \
		$(SER_SRC)

# ---- Binaries ----
erraid: $(ERRAID_SRC)
	$(CC) $(CFLAGS) -o erraid $(ERRAID_SRC)

tadmor: $(TADMOR_SRC)
	$(CC) $(CFLAGS) -o tadmor $(TADMOR_SRC)

# Nettoyage
clean:
	rm -f Tests/test_string/test_string
	rm -f Tests/test_arguments/test_arguments
	rm -f Tests/test_timing/test_timing
	rm -f Tests/test_command/test_command
	rm -f Tests/test_erraid/test_erraid
	rm -f erraid tadmor
	rm -f src/Serialisation/*.o
	rm -f src/erraid/*.o
	rm -f src/tadmor/*.o

distclean: clean
	rm -f tadmor