#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>

typedef struct path {
    char *cur_path;
    struct path *next;
} path_t;


typedef struct args {
    char *argument;
    struct args *next;
} args_t;

bool do_print = false;

void print_error() {
    char error_message[30] = "An error has occurred\n";
    write(STDERR_FILENO, error_message, strlen(error_message)); 
}

void print_path(path_t *head) {
    if (!head) {
        printf("list is empty\n");
        return;
    }
    path_t *temp = head;
    printf("Printing path...\n");
    while (temp) {
        printf("%s\n", temp->cur_path);
        temp = temp->next;
    }
}

void print_args(args_t *head) {
    if (!head) {
        printf("list is empty\n");
        return;
    }
    args_t *temp = head;
    printf("Printing arguments...\n");
    while (temp) {
        printf("%s\n", temp->argument);
        temp = temp->next;
    }
}

void free_path(path_t *head) {
    while (head) {
        path_t *cur = head;
        head = head->next;
        free(cur->cur_path);
        free(cur);
    }
}

path_t *do_path(path_t *head, args_t *cur_arg) {    
    free_path(head);  
    head = NULL;

    path_t *cur_path = NULL;
    while (cur_arg) {
        if (!head) {
            head = calloc(1, sizeof(path_t));
            head->cur_path = strdup(cur_arg->argument);

            cur_path = head;
        } else {
            path_t *new_path = calloc(1, sizeof(path_t));
            new_path->cur_path = strdup(cur_arg->argument);
            cur_path->next = new_path;
            cur_path = cur_path->next;
        }

        cur_arg = cur_arg->next;
    }

    return head;
}

bool last_char_is_pipe(char *arg) {
    return strcmp(arg + (strlen(arg) - 1), ">") == 0;
}

// returns a pointer to the redirect file, NULL otherwise
char *handle_pipe(int num_args, char ***args_ptr) {
    for (int i = 0; i < num_args; i++) {
        if (strlen((*args_ptr)[i]) > 1 && last_char_is_pipe((*args_ptr)[i])) {
            print_error();
            exit(1);
        }

        char *pipe_loc = strchr((*args_ptr)[i], '>');
        if (pipe_loc) {
            // there is a pipe operator somewhere in this multi-character argument, and we've confirmed that it is not the last character
            if (strlen((*args_ptr)[i]) == 1) {
                // if this argument is ONLY the pipe operator
                if (i == num_args - 1) {
                    // if the pipe argument is the LAST argument in the args list
                    print_error();
                    exit(1);
                }

                // the redirect file MUST be the next argument
                if (i + 1 < num_args - 1) {
                    // redirect file is NOT the last argument
                    print_error();
                    exit(1);
                }
                char *redirect_file = malloc(strlen((*args_ptr)[i + 1]) + 1);

                strcpy(redirect_file, (*args_ptr)[i + 1]);
                
                // don't include the piping operator AND redirect file in the passed arguments
                (*args_ptr)[i] = NULL;
                return redirect_file;
            }

            if ((*args_ptr)[i][0] == '>') {
                // first character is the >
                (*args_ptr)[i] = NULL;
            } else {
                *pipe_loc = '\0';
            }

            // otherwise this argument includes the redirect file
            // also, the way we build the args list guarantees NO spaces, so the following character MUST be the redirect file
            return pipe_loc + 1;
        }
    }

    return NULL;
}

void exec_process(char *path_to_exe, char **args, int num_args) {
    pid_t pid = fork();
    if (pid == 0) {
        // child process
        
        char *redirect_file = handle_pipe(num_args, &args);
        
        if (redirect_file) {
            // correctly formatted pipe
            if (do_print) {
                printf("PIPING output TO %s\n", redirect_file);
            }
            
            int fd = open(redirect_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0) {
                print_error();
                exit(1);
            }

            dup2(fd, STDOUT_FILENO);
            close(fd);         
        }

        execv(path_to_exe, args);

        if (do_print) {
            printf("execv failed!\n");
        }        
        exit(1);
        
    } else if (pid > 0) {
        // pause shell until child is done - wait only returns until child finishes
        if (do_print) {
            printf("I am the parent, my pid: %d, child pid: %d\n", getpid(), pid);
        }
        wait(NULL);
    } else {
        if (do_print) {
            printf("else in exec_process\n");
        }
        print_error();
    }
}

args_t *extract_args(char *line) {
    args_t *head = NULL;
    args_t *cur = NULL;
    while (line) {
        if (!head) {
            head = calloc(1, sizeof(args_t));
            head->argument = line;
            cur = head;
        } else {
            args_t *new = calloc(1, sizeof(args_t));
            new->argument = line;
            cur->next = new;
            cur = cur->next;
        }

        strsep(&line, " ");
    }

    size_t slen = strlen(cur->argument);
    if (slen > 0 && cur->argument[slen - 1] == '\n') {
        cur->argument[slen - 1] = '\0';
    }
    
    return head;
}

void free_args(args_t *head) {
    while (head) {
        // free everything
        args_t *cur = head;
        head = head->next;
        free(cur);
    }
}

char **create_array(args_t *head, char *cmd, int *size) {
    args_t *cur = head;
    *size = 0;

    // count number of arguments
    while (cur) {
        (*size)++;
        cur = cur->next;
    }

    char **res = malloc(sizeof(char*) * (*size + 2));

    int counter = 1;

    // copy over to array
    while (head) {
        res[counter] = head->argument;
        counter++;
        head = head->next;
    }

    res[*size + 1] = NULL;
    res[0] = cmd;
    (*size)++;

    return res;
}

char *trim_leading_whitespace(char *str) {
    while (*str == ' ') {
        str++;
    }

    return str;
}

void trim_trailing_whitespace(char **str) {
    // exclude NUL-terminator
    int len_str = strlen(*str) - 1;

    // exclude \n
    int i = 0;

    if ((*str)[len_str - i] == '\n') {
        i++;
    }

    while (i <= len_str && (*str)[len_str - i] == ' ') {
        i++;
    }

    (*str)[len_str - i + 1] = '\0';
}

int main(int argc, char *argv[]) {
    bool batch_mode = false;
    char *line = NULL;
    char *line_start = NULL;
    FILE *fp = NULL; 

    if (argc > 1) {
        if (argc > 2) {
            // too many input batch files
            print_error();
            exit(1);
        }

        batch_mode = true;
        fp = fopen(argv[1], "r");
        if (!fp) {
            if (do_print) {
                printf("fp is NULL\n");
            }
            print_error();
            exit(1);
        }
    }

    path_t *path_head = calloc(1, sizeof(path_t));
    char *cur_path = strdup("/bin");
    path_head->cur_path = cur_path;

    size_t len = 0;
    while (true) {      
        ssize_t bytes_read;  
        if (batch_mode) {
            bytes_read = getline(&line, &len, fp);            
        } else {
            printf("wish> ");
            bytes_read = getline(&line, &len, stdin);
        }


        if (!line || bytes_read == -1) {
            break;
        }


        line_start = line;

        line = trim_leading_whitespace(line);
        trim_trailing_whitespace(&line);

        char *cmd = strsep(&line, " ");

        args_t *args_head = NULL;
        
        if (line) {
            args_head = extract_args(line);            
        } else if (cmd[strlen(cmd) - 1] == '\n') {
            // handle one word command
            cmd[strlen(cmd) - 1] = '\0';
        }

        if (do_print) {
            printf("%s\n", cmd);
        }

        if (strcmp(cmd, "exit") == 0) {
            if (do_print) {
                printf("exiting...\n");
            }
            if (args_head) {
                if (do_print) {
                    printf("exit has an additional arg\n");
                }
                print_error();
            } else {
                free(line_start);
                free_path(path_head);
                free_args(args_head);

                exit(0);
            }
        } else if (strcmp(cmd, "cd") == 0) {
            int num_args = 0;
            args_t *cur = args_head;
            while (cur) {
                num_args++;
                cur = cur->next;
            }

            if (num_args != 1) {
                if (do_print) {
                    printf("num_args for cd != 1\n");
                }
                print_error();
            } else {
                char *dest = args_head->argument; // 'c', 'd', '\0'
                if (chdir(dest) != 0) {
                    if (do_print) {
                        printf("chdir dest returned something apart from 0\n");
                    }
                    print_error();
                }
            }
        } else if (strcmp(cmd, "path") == 0 || strcmp(cmd, "path\n") == 0) {
            path_head = do_path(path_head, args_head);
        } else if (strcmp(cmd, "pp\n") == 0) {
            print_path(path_head);
        } else {
            // not a built in command
            bool found = false;
            path_t *cur = path_head;

            while (cur && !found) {
                int malloc_size = strlen(cur->cur_path) + strlen(cmd) + 2; // +2 includes '/' and '\0'
                char *path_to_exe = calloc(1, malloc_size); 
                snprintf(path_to_exe, malloc_size, "%s/%s", cur->cur_path, cmd);

                if (access(path_to_exe, X_OK) == 0) {
                    // found command to execute in the path
                    int args_arr_size = 0;

                    // args array includes the command as the 0th element
                    char **args = create_array(args_head, cmd, &args_arr_size);
                    exec_process(path_to_exe, args, args_arr_size);
                    if (do_print) {
                        printf("everythign after exec-process...\n");
                        printf("pid: %d\n", getpid());
                    }
                    
                    free(args);
                    found = true;
                }

                free(path_to_exe);
                cur = cur->next;
            }

            if (!found) {
                if (do_print) {
                    printf("found = false, pid: %d\n", getpid());
                }
                print_error();
            }
        }

        free(line_start);
        line = NULL;
        free_args(args_head);
    }
    

    free_path(path_head);
    return 0;
}