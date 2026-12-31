#define _XOPEN_SOURCE 700

#include "header.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <pthread.h>
#include <semaphore.h>

#define MAX_EXT 1000				// numero maximo de extensoes diferentes
#define MAX_THREADS 16				// numero maximo de threads
#define MAX_ENTRADAS 1000			// numero maximo de entradas na pasta inicial

long total_ficheiros = 0;		// contadores globais (partilhados pelas threads)
long total_pastas = 0;
long long total_bytes = 0;

char extensoes[MAX_EXT][16];		// nomes das extensoes encontradas (ex: ".c")
long conta_ext[MAX_EXT];		// quantos ficheiros ha de cada extensao
int num_ext = 0;

char entradas[MAX_ENTRADAS][512];	// entradas da pasta inicial (o trabalho a dividir)
int num_entradas = 0;
int num_threads = 1;
char pasta_inicial[256];			// pasta a indexar (copia do argumento)

sem_t sem;				// semaforo que protege os contadores (seccao critica)

void percorrer_pasta(const char *pasta);

// conta mais um ficheiro na extensao do nome dado
void contar_extensao(const char *nome) {
	const char *ext = strrchr(nome, '.');	// ultimo ponto do nome
	int i;

	if (ext == NULL || ext == nome)		// sem ponto, ou ficheiro escondido (ex: .gitignore)
		ext = "(sem extensao)";

	for (i = 0; i < num_ext; i++) {
		if (strcmp(extensoes[i], ext) == 0) {
			conta_ext[i]++;
			return;
		}
	}

	if (num_ext < MAX_EXT) {		// extensao nova
		strncpy(extensoes[num_ext], ext, 15);
		extensoes[num_ext][15] = '\0';
		conta_ext[num_ext] = 1;
		num_ext++;
	}
}

// se for pasta entra nela, se for ficheiro conta-o
void processar_entrada(const char *caminho) {
	struct stat info;

	if (lstat(caminho, &info) == -1) {
		perror("Erro no lstat");
		return;
	}

	if (S_ISDIR(info.st_mode)) {
		sem_wait(&sem);
		total_pastas++;
		sem_post(&sem);
		percorrer_pasta(caminho);
	}
	else if (S_ISREG(info.st_mode)) {
		sem_wait(&sem);
		total_ficheiros++;
		total_bytes += info.st_size;
		contar_extensao(strrchr(caminho, '/') + 1);	// so o nome, sem a pasta
		sem_post(&sem);
	}
}

// percorre todas as entradas de uma pasta
void percorrer_pasta(const char *pasta) {
	DIR *dir;
	struct dirent *entrada;
	char caminho[1024];

	dir = opendir(pasta);
	if (dir == NULL) {
		perror("Erro no opendir");
		return;
	}

	while ((entrada = readdir(dir)) != NULL) {
		if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
			continue;
		snprintf(caminho, sizeof(caminho), "%s/%s", pasta, entrada->d_name);
		processar_entrada(caminho);
	}

	if (closedir(dir) == -1)
		perror("Erro no closedir");
}

// cada thread trata as entradas id, id+N, id+2N, ...
void *tarefa_indexer(void *arg) {
	long id = (long) arg;
	int i;

	for (i = id; i < num_entradas; i += num_threads)
		processar_entrada(entradas[i]);

	return NULL;
}

// thread principal do indexer: divide o trabalho, espera pelas threads e imprime o relatorio
void *tarefa_principal(void *arg) {
	pthread_t tid[MAX_THREADS];
	DIR *dir;
	struct dirent *entrada;
	long i;

	(void) arg;

	total_ficheiros = 0;
	total_pastas = 0;
	total_bytes = 0;
	num_ext = 0;
	num_entradas = 0;

	// guarda as entradas da pasta inicial, para as dividir pelas threads
	dir = opendir(pasta_inicial);
	if (dir == NULL) {
		perror("Erro no opendir");
		return NULL;
	}
	while ((entrada = readdir(dir)) != NULL && num_entradas < MAX_ENTRADAS) {
		if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
			continue;
		snprintf(entradas[num_entradas], 512, "%s/%s", pasta_inicial, entrada->d_name);
		num_entradas++;
	}
	if (closedir(dir) == -1)
		perror("Erro no closedir");

	if (sem_init(&sem, 0, 1) == -1) {		// semaforo a 1: so uma thread de cada vez
		perror("Erro no sem_init");
		return NULL;
	}

	for (i = 0; i < num_threads; i++) {
		if (pthread_create(&tid[i], NULL, tarefa_indexer, (void *) i) != 0) {
			fprintf(stderr, "Erro na criacao da thread\n");
			num_threads = i;		// so espera pelas que foram criadas
			break;
		}
	}
	for (i = 0; i < num_threads; i++)
		pthread_join(tid[i], NULL);

	sem_destroy(&sem);

	printf("\n=== Relatorio do indexer: %s ===\n", pasta_inicial);
	printf("Pastas: %ld\n", total_pastas);
	printf("Ficheiros: %ld\n", total_ficheiros);
	printf("Tamanho total: %lld bytes\n", total_bytes);
	printf("Ficheiros por extensao:\n");
	for (i = 0; i < num_ext; i++)
		printf("  %-15s %ld\n", extensoes[i], conta_ext[i]);

	return NULL;
}

// comando: indexer <diretoria> [-t num_threads]
// corre em background: lanca a thread principal e volta logo ao prompt
void execute_indexer(CMD *cmd) {
	pthread_t principal;

	if (cmd->argv[1] == NULL) {
		fprintf(stderr, "Uso: indexer <diretoria> [-t num_threads]\n");
		return;
	}

	num_threads = 1;
	if (cmd->argv[2] != NULL && strcmp(cmd->argv[2], "-t") == 0 && cmd->argv[3] != NULL)
		num_threads = atoi(cmd->argv[3]);
	if (num_threads < 1 || num_threads > MAX_THREADS)
		num_threads = 1;

	// copia o caminho, porque a lista de comandos e libertada a seguir
	snprintf(pasta_inicial, sizeof(pasta_inicial), "%s", cmd->argv[1]);

	if (pthread_create(&principal, NULL, tarefa_principal, NULL) != 0) {
		fprintf(stderr, "Erro na criacao da thread\n");
		return;
	}
	pthread_detach(principal);		// ninguem faz join: liberta-se sozinha quando acabar
	printf("indexer a correr em background...\n");
}