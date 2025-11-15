CC=gcc
CFLAGS=-Wall -Wextra -g

# Compilation du test String
test_string: Tests/test_string/test_string.c Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_string/test_string Tests/test_string/test_string.c Serialisation/String.c

# Nettoyage
clean:
	rm -f Tests/test_string/test_string
	rm -f Tests/test_arguments/test_arguments
	rm -f Serialisation/*.o

# Compilation du test arguments
test_arguments: Tests/test_arguments/test_arguments.c Serialisation/Arguments.c Serialisation/String.c
	$(CC) $(CFLAGS) -o Tests/test_arguments/test_arguments \
		Tests/test_arguments/test_arguments.c \
		Serialisation/Arguments.c \
		Serialisation/String.c

# Nettoyage
clean_arguments:
	rm -f Tests/test_arguments/test_arguments