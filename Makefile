CC=gcc
CFLAGS=-Wall -Wextra -g

# Compilation du test String
test_string: Test/tests_string.c Serialisation/String.c
	$(CC) $(CFLAGS) -o tests_string Test/tests_string.c Serialisation/String.c

# Nettoyage
clean:
	rm -f test_string *.o Serialisation/*.o tests/*.o
