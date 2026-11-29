// =====================================================================
// disco.cpp - leitura e gravacao de bytes no arquivo-imagem
// Unico arquivo do projeto que usa fseek/fread/fwrite.
//
// Toda funcao comeca com fseek: alem de posicionar no byte certo,
// isso e obrigatorio em C quando se alterna entre fread e fwrite
// no mesmo arquivo.
// =====================================================================
#include "malloca.hpp"
#include <string.h>   // memcmp, memset
#include <unistd.h>   // fsync

// Variaveis globais declaradas com extern no malloca.hpp
FILE*      img = NULL;
BootRecord boot;

// Abre a imagem para leitura e escrita e confere se foi formatada pelo malloca
bool abrir_imagem(const char* caminho) {
    img = fopen(caminho, "r+b");
    if (img == NULL) {
        printf("Erro: arquivo-imagem '%s' nao encontrado.\n", caminho);
        return false;
    }

    fseek(img, 0, SEEK_SET);
    bool leu = fread(&boot, sizeof(BootRecord), 1, img) == 1;

    // D2: assinatura "malloca" no offset 19 e geometria 512 bytes / 1 setor por bloco
    if (!leu || memcmp(boot.assinatura, ASSINATURA, 7) != 0 ||
        boot.bytes_por_setor != TAM_BLOCO || boot.setores_por_bloco != 1) {
        printf("Erro: arquivo-imagem invalido ou nao formatado com o sistema malloca.\n");
        fclose(img);
        img = NULL;
        return false;
    }
    return true;
}

// Le os 512 bytes do bloco n (D3: endereco absoluto, bloco 0 = Boot Record)
void ler_bloco(uint32_t n, void* buf) {
    fseek(img, (long)n * TAM_BLOCO, SEEK_SET);
    fread(buf, TAM_BLOCO, 1, img);
}

// Grava 512 bytes no bloco n
void gravar_bloco(uint32_t n, const void* buf) {
    fseek(img, (long)n * TAM_BLOCO, SEEK_SET);
    fwrite(buf, TAM_BLOCO, 1, img);
}

// Salva a copia em memoria do Boot Record no bloco 0
void gravar_boot() {
    gravar_bloco(0, &boot);
}

// Entrada i do Root fica no byte 512 + i * 64 (D1)
Entrada ler_entrada(int i) {
    Entrada e;
    fseek(img, (long)INICIO_ROOT * TAM_BLOCO + i * 64, SEEK_SET);
    fread(&e, sizeof(Entrada), 1, img);
    return e;
}

void gravar_entrada(int i, Entrada e) {
    fseek(img, (long)INICIO_ROOT * TAM_BLOCO + i * 64, SEEK_SET);
    fwrite(&e, sizeof(Entrada), 1, img);
}

// Preenche os 64 bytes da entrada com 0x00 (status = LIVRE) (D8)
void zerar_entrada(int i) {
    Entrada e;
    memset(&e, 0, sizeof(Entrada));
    gravar_entrada(i, e);
}

// Transforma o bloco em um no livre: 512 bytes zerados + {numero, proximo} (D9)
void gravar_no(uint32_t bloco, uint32_t proximo) {
    NoLivre no;
    memset(&no, 0, sizeof(NoLivre));
    no.numero_bloco  = bloco;
    no.proximo_bloco = proximo;
    gravar_bloco(bloco, &no);
}

// Garante que tudo foi realmente gravado no disco fisico (D8)
void sincronizar() {
    fflush(img);
    fsync(fileno(img));
}
