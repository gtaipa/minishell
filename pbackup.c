// objetivo : realizar cópias de segurança de diretorio x para diretorio y : <x> > <y> -j <num_threads>

#include "header.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <pthread.h>
#include <semaphore.h>
#include <fcntl.h>
#include <string.h>
#include <dirent.h>

#define BUFFER_SIZE 10000

typedef struct {
    char *buffer[BUFFER_SIZE];
    int in;
    int out;
    const char *origem;
    const char *destino;
    int num_threads;
    sem_t ocupado;
    sem_t livre;
    pthread_mutex_t mutex;
} circular_buffer;

void *produtor_fn(void *arg);
void *consumidores_fn(void *arg);
void percorrer_subdiretorios(circular_buffer *b, const char *pasta_atual);
void inserir_buffer(circular_buffer *b, char *valor);

void execute_pbackup(CMD *cmd) {
    if (cmd->argv[1] == NULL || cmd->argv[2] == NULL || cmd->argv[4] == NULL) {
        printf("Uso: pbackup <origem> <destino> -j <num_threads>\n");
        return;
    }

    int num_threads = atoi(cmd->argv[4]); 
    if (num_threads <= 0) {
        printf("Número de threads inválido.\n");
        return;
    }

    pthread_t produtor;
    pthread_t *consumidores = malloc(num_threads * sizeof(pthread_t));
    if (consumidores == NULL) {
        perror("malloc");
        return;
    }

    circular_buffer b;
    b.in = 0;
    b.out = 0;
    b.origem = cmd->argv[1];
    b.destino = cmd->argv[2];
    b.num_threads = num_threads;

    pthread_mutex_init(&b.mutex, NULL);
    sem_init(&b.ocupado, 0, 0);
    sem_init(&b.livre, 0, BUFFER_SIZE);

    pthread_create(&produtor, NULL, produtor_fn, &b);
    for (int i = 0; i < num_threads; i++) {
        pthread_create(&consumidores[i], NULL, consumidores_fn, &b);
    }

    pthread_join(produtor, NULL);
    for (int i = 0; i < num_threads; i++) {
        pthread_join(consumidores[i], NULL);
    }

    free(consumidores);
    pthread_mutex_destroy(&b.mutex);
    sem_destroy(&b.ocupado);
    sem_destroy(&b.livre);
}

void inserir_buffer(circular_buffer *b, char *valor) {
    sem_wait(&b->livre);
    pthread_mutex_lock(&b->mutex);
    b->buffer[b->in] = valor;
    b->in = (b->in + 1) % BUFFER_SIZE;
    pthread_mutex_unlock(&b->mutex);
    sem_post(&b->ocupado);
}

void percorrer_subdiretorios(circular_buffer *b, const char *pasta_atual) {
    DIR *dir = opendir(pasta_atual);
    if (dir == NULL) {
        perror("opendir");
        return;
    }

    struct dirent *ficheiro_atual;
    while ((ficheiro_atual = readdir(dir)) != NULL) {
        if (strcmp(ficheiro_atual->d_name, ".") == 0 || strcmp(ficheiro_atual->d_name, "..") == 0) {
            continue;
        }

        char caminho[1024];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta_atual, ficheiro_atual->d_name);

        if (ficheiro_atual->d_type == DT_DIR) {
            percorrer_subdiretorios(b, caminho);
        } else {
            inserir_buffer(b, strdup(caminho));
        }
    }

    closedir(dir);
}

void *produtor_fn(void *arg) {
    circular_buffer *b = (circular_buffer *)arg;

    percorrer_subdiretorios(b, b->origem);

    for (int i = 0; i < b->num_threads; i++) {
        inserir_buffer(b, NULL);
    }

    return NULL;
}

void *consumidores_fn(void *arg) {
    circular_buffer *b = (circular_buffer *)arg;

    while (1) {
        sem_wait(&b->ocupado);
        pthread_mutex_lock(&b->mutex);
        char *caminho = b->buffer[b->out];
        b->out = (b->out + 1) % BUFFER_SIZE;
        pthread_mutex_unlock(&b->mutex);
        sem_post(&b->livre);

        if (caminho == NULL) {
            break;
        }

        int fd_origem = open(caminho, O_RDONLY);
        int fd_destino = open(b->destino, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_origem == -1 || fd_destino == -1) {
            perror("open");
            if (fd_origem != -1) close(fd_origem);
            if (fd_destino != -1) close(fd_destino);
            free(caminho);
            continue;
        }

        char buf[4096];
        int n;
        while ((n = read(fd_origem, buf, sizeof(buf))) > 0) {
            write(fd_destino, buf, n);
        }

        close(fd_origem);
        close(fd_destino);
        free(caminho);
    }

    return NULL;
}