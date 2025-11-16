#include "Command.h"
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>


int run_command_if_simple(const command *cmd,
                          const char *stdout_path,
                          const char *stderr_path);

int run_command_if_complexe(const command *cmd,
                          const char *stdout_path,
                          const char *stderr_path);

