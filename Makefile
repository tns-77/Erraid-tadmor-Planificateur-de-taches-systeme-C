CC=gcc
CFLAGS = -Wall -Wextra -g \
         -Isrc/Serialisation \
         -Isrc/erraid \
         -Isrc/Task

# Compilation du test String
test_string: Tests/test_string/test_string.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_string/test_string Tests/test_string/test_string.c src/Serialisation/String.c

# Nettoyage
clean:
	rm -f Tests/test_string/test_string
	rm -f Tests/test_arguments/test_arguments
	rm -f src/Serialisation/*.o

# Compilation du test arguments
test_arguments: Tests/test_arguments/test_arguments.c src/Serialisation/Arguments.c src/Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_arguments/test_arguments \
		Tests/test_arguments/test_arguments.c \
		src/Serialisation/Arguments.c \
		src/Serialisation/String.c

# Nettoyage
clean_arguments:
	rm -f Tests/test_arguments/test_arguments