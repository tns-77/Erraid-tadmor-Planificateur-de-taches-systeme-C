CC=gcc
CFLAGS = -Wall -Wextra -g \
         -Isrc/Serialisation \
         -Isrc/erraid \

# Compilation du test String
test_string: Tests/test_string/test_string.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_string/test_string Tests/test_string/test_string.c src/Serialisation/String.c

# Nettoyage
clean:
	rm -f Tests/test_string/test_string
	rm -f Tests/test_arguments/test_arguments
	rm -f Tests/test_erraid/test_erraid
	rm -f src/Serialisation/*.o
	rm -f src/erraid/*.o


# Compilation du test arguments
test_arguments: Tests/test_arguments/test_arguments.c src/Serialisation/Arguments.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_arguments/test_arguments \
		Tests/test_arguments/test_arguments.c \
		src/Serialisation/Arguments.c \
		src/Serialisation/String.c

# Nettoyage
clean_arguments:
	rm -f Tests/test_arguments/test_arguments

test_erraid: Tests/test_erraid/test_erraid.c \
             src/erraid/Erraid.c \
             src/erraid/Task.c \
             src/Serialisation/Command.c \
             src/Serialisation/Timing.c \
             src/Serialisation/Arguments.c \
             src/Serialisation/String.c \
             src/Serialisation/integers.c
	$(CC) $(CFLAGS) -o Tests/test_erraid/test_erraid \
        Tests/test_erraid/test_erraid.c \
        src/erraid/Erraid.c \
        src/erraid/Task.c \
        src/Serialisation/Command.c \
        src/Serialisation/Timing.c \
        src/Serialisation/Arguments.c \
        src/Serialisation/String.c \
        src/Serialisation/integers.c


clean_erraid:
	rm -f Tests/test_erraid/test_erraid
