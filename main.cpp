// =====================================================================
// main.cpp - linha de comando (secao 11): le o comando e chama a funcao certa
// =====================================================================
#include "malloca.hpp"
#include <string.h>   // strcmp
#include <stdlib.h>   // strtoul

static void mostrar_uso() {
    printf("Uso:\n");
    printf("  ./malloca formatar <arquivo_imagem> <num_setores>\n");
    printf("  ./malloca copiar_para_sa <arquivo_imagem> <caminho_origem_hd>\n");
    printf("  ./malloca copiar_para_hd <arquivo_imagem> <nome_arquivo_sa> <caminho_destino_hd>\n");
    printf("  ./malloca listar <arquivo_imagem>\n");
    printf("  ./malloca remover <arquivo_imagem> <nome_arquivo_sa>\n");
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        mostrar_uso();
        return 1;
    }

    const char* comando = argv[1];
    const char* imagem  = argv[2];

    if (strcmp(comando, "formatar") == 0 && argc == 4) {
        // valores acima de 32 bits viram o maximo, para o formatar recusar
        unsigned long setores = strtoul(argv[3], NULL, 10);
        if (setores > 0xFFFFFFFF) setores = 0xFFFFFFFF;
        return formatar(imagem, (uint32_t)setores);
    }
    if (strcmp(comando, "copiar_para_sa") == 0 && argc == 4)
        return copiar_para_sa(imagem, argv[3]);

    if (strcmp(comando, "copiar_para_hd") == 0 && argc == 5)
        return copiar_para_hd(imagem, argv[3], argv[4]);

    if (strcmp(comando, "listar") == 0 && argc == 3)
        return listar(imagem);

    if (strcmp(comando, "remover") == 0 && argc == 4)
        return remover(imagem, argv[3]);

    mostrar_uso();
    return 1;
}