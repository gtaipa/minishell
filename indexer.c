#define _XOPEN_SOURCE 700

#include "header.h"
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

long total_ficheiros = 0;		// contadores globais (mais tarde partilhados pelas threads)
long total_pastas = 0;
long long total_bytes = 0;

// percorre a pasta e todas as subpastas, atualizando os contadores
void percorrer_pasta(const char *pasta) {
	DIR *dir;
	struct dirent *entrada;
	struct stat info;
	char caminho[1024];

	dir = opendir(pasta);
	if (dir == NULL) {
		perror("Erro ao abrir a pasta com opendir");
		return;
	}

	while ((entrada = readdir(dir)) != NULL) {
		if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
			continue;				// ignora a propria pasta e a pasta pai

		snprintf(caminho, sizeof(caminho), "%s/%s", pasta, entrada->d_name);

		if (stat(caminho, &info) == -1) {
			perror("Erro ao obter informacao com stat");
			continue;
		}

		if (S_ISDIR(info.st_mode)) {
			total_pastas++;
			percorrer_pasta(caminho);		// entra na subpasta
		}
		else if (S_ISREG(info.st_mode)) {
			total_ficheiros++;
			total_bytes += info.st_size;
		}
	}

	if (closedir(dir) == -1)
		perror("Erro ao fechar a pasta com closedir");
}

// comando: indexer <diretoria> [-t num_threads]
void execute_indexer(CMD *cmd) {
	if (cmd->argv[1] == NULL) {
		fprintf(stderr, "Uso: indexer <diretoria> [-t num_threads]\n");
		return;
	}

	total_ficheiros = 0;
	total_pastas = 0;
	total_bytes = 0;

	percorrer_pasta(cmd->argv[1]);

	printf("Pastas: %ld\n", total_pastas);
	printf("Ficheiros: %ld\n", total_ficheiros);
	printf("Tamanho total: %lld bytes\n", total_bytes);
}