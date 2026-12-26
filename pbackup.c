// objetivo : realizar cópias de segurança de diretorio x para diretorio y  :<x> > <y> -j <num_threads>

#include "header.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <pthread.h>
#include <semaphore.h>
#include <fcntl.h>

#define BUFFER_SIZE 10000

typedef struct {
    char *buffer[BUFFER_SIZE];
    int in;
    int out; 

} circular_buffer;
// semaforos e mutex acessíveis por todas as funções
sem_t ocupado, livre;
pthread_mutex_t mutex;

void *produtor_fn(void *arg);
void *consumidores_fn(void *arg);

// criar thread main : produtora 
void execute_pbackup (CMD *cmd) {
    // tira o numero de threads desejado pelo utilizador 
    int num_threads = atoi(cmd->argv[4]);
    if (num_threads <= 0) {
        printf("Número de threads inválido.\n");
        return;
    }
    pthread_t produtor;
    // aloca a memoria dinamica para as threads consumidoras 
    pthread_t *consumidores = malloc(num_threads * sizeof(pthread_t));

    pthread_mutex_init(&mutex, NULL);
    sem_init(&ocupado, 0, 0);
    sem_init(&livre, 0, BUFFER_SIZE);

    circular_buffer b;
b.in = 0;
b.out = 0;

// lança o unico thread produtor
pthread_create(&produtor, NULL, produtor_fn, &b);
// lança threads consumidoras
for (int i = 0; i < num_threads; i++) {
    pthread_create(&consumidores[i], NULL, consumidores_fn, &b);
}
    //Percorre a estrutura de pastas da diretoria de origem e insere os caminhos dos ficheiros encontrados num Buffer Circular





    // termina com join para nao terminar as outras threads
    for (int i = 0; i < num_threads; i++) {
        pthread_join(consumidores[i], NULL);
    }
  
    free(consumidores);
}

void *consumidores_fn(void *arg) {
    // cada consumidor recebe a sua parte da tarefa 
    circular_buffer *b = (circular_buffer *)arg;
    while (1) {
        // espera que haja ficheiros no buffer
        sem_wait(&ocupado);
        pthread_mutex_lock(&mutex);
        char *caminho = b->buffer[b->out];
        b->out = (b->out + 1) % BUFFER_SIZE;
        pthread_mutex_unlock(&mutex);
        sem_post(&livre);

        // fora do mutex: copia o ficheiro
        int fd_origem = open(caminho, O_RDONLY);
        int fd_destino = open(b->destino, O_WRONLY | O_CREAT | O_TRUNC, 0644);

        char buf[4096];
        int n;
        // copia o conteudo do ficheiro de origem para o ficheiro de destino
        while ((n = read(fd_origem, buf, sizeof(buf))) > 0) {
            write(fd_destino, buf, n);
        }

        close(fd_origem);
        close(fd_destino);
        free(caminho);
    }
    return NULL;
}


void *produtor_fn(void *arg) {
    // fazer cast dos argumentos
    circular_buffer *b = (circular_buffer *)arg;

    // abrir o diretorio de origem
    DIR *dir = opendir(b->origem);
    if (dir == NULL) {
        return NULL;
    }

//dirent guarda cinformacoes sobre os ficheiros do diretorio em campos diferentes
    struct dirent *ficheiro_atual;
    // readdir aponta para o proximo diretorio e devolve NULL quando nao houver mais diretorios
    while ((ficheiro_atual = readdir(dir)) != NULL) {
        // ignorar as pastas especiais "." e ".."
        if (strcmp(ficheiro_atual->d_name, ".") == 0 || strcmp(ficheiro_atual->d_name, "..") == 0) {
            continue;
        }

        // juntar "pasta/nome_do_ficheiro" numa string
        char caminho[1024];
        snprintf(caminho, sizeof(caminho), "%s/%s", b->origem, ficheiro_atual->d_name);

        // esperar que haja espaço vazio no buffer
        sem_wait(&livre);
        pthread_mutex_lock(&mutex);
        // guardar uma cópia do caminho na posição "in" e avançar
        b->buffer[b->in] = strdup(caminho);// strdup serve para colocar cada dominio a frente umd o outro e nao escrever por cima 
        b->in = (b->in + 1) % BUFFER_SIZE;
        pthread_mutex_unlock(&mutex);
        // avisar as consumidoras que há 1 ficheiro novo
        sem_post(&ocupado);
    }

    // fechar o diretorio
    closedir(dir);
    return NULL;
}