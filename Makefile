CC=gcc
CFLAGS = -Wall -Wextra -g \
         -Isrc/Serialisation \
         -Isrc/erraid

# cible par défaut
all: erraid

# Compilation du test String
test_string: Tests/test_string/test_string.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_string/test_string Tests/test_string/test_string.c src/Serialisation/String.c


# Compilation du test arguments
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

test_command: Tests/test_command/test_command.c src/Serialisation/Command.c src/Serialisation/Arguments.c src/Serialisation/String.c src/Serialisation/Timing.c src/Serialisation/integers.c
	$(CC) $(CFLAGS) -o Tests/test_command/test_command \
		Tests/test_command/test_command.c \
		src/Serialisation/Command.c \
		src/Serialisation/Arguments.c \
		src/Serialisation/String.c \
		src/Serialisation/Timing.c \
		src/Serialisation/integers.c

test_erraid: Tests/test_erraid/test_erraid.c \
             src/erraid/Erraid.c \
             src/erraid/Task.c \
             src/erraid/Exec_command.c \
             src/Serialisation/Command.c \
             src/Serialisation/Timing.c \
             src/Serialisation/Arguments.c \
             src/Serialisation/String.c \
             src/Serialisation/integers.c
	$(CC) $(CFLAGS) -o Tests/test_erraid/test_erraid \
        Tests/test_erraid/test_erraid.c \
        src/erraid/Erraid.c \
        src/erraid/Task.c \
        src/erraid/Exec_command.c \
        src/Serialisation/Command.c \
        src/Serialisation/Timing.c \
        src/Serialisation/Arguments.c \
        src/Serialisation/String.c \
        src/Serialisation/integers.c

erraid: src/erraid/Main.c src/erraid/Erraid.c src/erraid/Task.c src/erraid/Exec_command.c src/Serialisation/Command.c src/Serialisation/Timing.c src/Serialisation/Arguments.c src/Serialisation/String.c src/Serialisation/integers.c
	$(CC) $(CFLAGS) -o erraid \
		src/erraid/Main.c \
		src/erraid/Erraid.c \
		src/erraid/Task.c \
		src/erraid/Exec_command.c \
		src/Serialisation/Command.c \
		src/Serialisation/Timing.c \
		src/Serialisation/Arguments.c \
		src/Serialisation/String.c \
		src/Serialisation/integers.c

# Nettoyage
clean:
	rm -f Tests/test_string/test_string
	rm -f Tests/test_arguments/test_arguments
	rm -f Tests/test_timing/test_timing
	rm -f Tests/test_command/test_command
	rm -f Tests/test_erraid/test_erraid
	rm -f erraid
	rm -f src/Serialisation/*.o
	rm -f src/erraid/*.o

distclean: clean
	rm -f tadmor